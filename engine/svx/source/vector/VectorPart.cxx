/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <svx/VectorPart.hxx>

#include "VectorLineLook.hxx"

#include <basegfx/range/b2drange.hxx>
#include <drawinglayer/processor2d/VectorResourceCache.hxx>
#include <o3tl/safeint.hxx>
#include <officecfg/Office/Common.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewsh.hxx>
#include <tools/json_writer.hxx>

#include <algorithm>
#include <set>

namespace svx::vector
{
Version PartVersions::stepFrom(Version nSinceVersion, bool bPush) const
{
    if (bPush)
        nSinceVersion = Version(mnLastSentVersion);
    else if (!mbServed)
        return Version::Whole;
    const sal_uInt64 nSince = nSinceVersion.get();
    if (nSince > mnVersion || nSince < mnFirstVersion)
        return Version::Whole;
    return nSinceVersion;
}

void PartVersions::noteWritten(bool bPush)
{
    if (bPush)
        mnLastSentVersion = mnVersion;
    else if (!mbServed)
    {
        mbServed = true;
        mnLastSentVersion = mnVersion;
    }
}

bool writePart(tools::JsonWriter& rWriter, PartVersions& rVersions, Version nSinceVersion,
               bool bPush, const PartCallbacks& rCallbacks)
{
    // A push goes to the clients that hold the part.
    if (bPush && !rVersions.isServed())
        return false;

    const Version nFrom = rVersions.stepFrom(nSinceVersion, bPush);
    const bool bDelta = nFrom != Version::Whole;

    // A change only marked what may differ. The comparison decides whether the version moves, so
    // it runs before the version is looked at and written.
    rCallbacks.maResolve(nFrom);

    if (bPush && !rVersions.isChangedSince(nFrom)
        && !(rCallbacks.maIsPushDue && rCallbacks.maIsPushDue()))
        return false;

    rCallbacks.maWriteHeader(bDelta);
    writeAnswerVersions(rWriter, nFrom, rVersions.getVersion());

    // The order names every entry of the part, so a delta carries it only when it changed after
    // the version the delta steps from.
    if (bDelta && rCallbacks.maWriteOrder && rVersions.getOrderVersion() > nFrom.get())
        rCallbacks.maWriteOrder();

    rCallbacks.maWriteEntries(nFrom);

    // The answer named a version, so a client that pulled it holds the part from here on.
    rVersions.noteWritten(bPush);
    return true;
}

void writeAnswerHeader(tools::JsonWriter& rWriter, bool bDelta, sal_Int32 nMode,
                       std::string_view rPartId, sal_Int32 nEpoch)
{
    rWriter.put("type", bDelta ? std::string_view("vectorprimitivesdelta")
                               : std::string_view("vectorprimitives"));
    rWriter.put("mode", nMode);
    if (!rPartId.empty())
        rWriter.put("partId", rPartId);
    rWriter.put("epoch", nEpoch);
    // a line says only what differs from these, which a full answer carries for the client to
    // keep
    if (!bDelta)
    {
        writeLineLookDefaults(rWriter);
        // how sharp the pictures of 3D scenes come at most: the pixels of one picture, and the
        // zoom in percent beyond which no sharper one is drawn
        auto aPictures = rWriter.startNode("scenePictures");
        rWriter.put("mostPixels",
                    sal_Int64(officecfg::Office::Common::Drawinglayer::ScenePicturePixelLimit::get()));
        rWriter.put("mostZoom",
                    sal_Int64(officecfg::Office::Common::Drawinglayer::ScenePictureZoomLimit::get()));
    }
}

void writeAnswerVersions(tools::JsonWriter& rWriter, Version nFrom, sal_uInt64 nVersion)
{
    if (nFrom != Version::Whole)
        rWriter.put("from", sal_Int64(nFrom.get()));
    rWriter.put("version", sal_Int64(nVersion));
}

std::string_view commandNameOf(std::string_view rCommand)
{
    static constexpr std::string_view aPrefix(".uno:");
    if (!rCommand.starts_with(aPrefix))
        return {};
    rCommand.remove_prefix(aPrefix.size());
    return rCommand.substr(0, rCommand.find('?'));
}

PartCommand partCommandOf(std::string_view rCommand)
{
    const std::string_view aName = commandNameOf(rCommand);
    if (aName == "VectorPrimitives")
        return PartCommand::Primitives;
    if (aName == "VectorRenderingGraphics")
        return PartCommand::Graphic;
    if (aName == "VectorRenderingFont")
        return PartCommand::Font;
    if (aName == "VectorForgetPart")
        return PartCommand::ForgetPart;
    return PartCommand::None;
}

PartRequest readPartRequest(std::string_view rCommand, sal_Int32 nEpoch)
{
    PartRequest aRequest;
    aRequest.maParameters = KitHelper::parseCommandParameters(OUString::fromUtf8(rCommand));
    const std::map<OUString, OUString>& rParameters = aRequest.maParameters;

    if (auto it = rParameters.find(u"partid"_ustr); it != rParameters.end())
        aRequest.maPartId = it->second.toUtf8();
    if (auto it = rParameters.find(u"mode"_ustr); it != rParameters.end())
        aRequest.moMode = it->second.toInt32();
    if (auto it = rParameters.find(u"since"_ustr); it != rParameters.end())
    {
        // A value below the first version names no version, so it stays Version::Whole.
        const sal_Int64 nSince = it->second.toInt64();
        if (nSince >= sal_Int64(Version::First.get()))
            aRequest.mnSinceVersion = Version(nSince);
    }
    if (auto it = rParameters.find(u"requestid"_ustr); it != rParameters.end())
        aRequest.moRequestId = it->second.toInt64();

    // A version of another epoch, or one that names no epoch, says nothing about this document,
    // so the client is served the part whole.
    auto itEpoch = rParameters.find(u"epoch"_ustr);
    aRequest.mbSameEpoch = itEpoch != rParameters.end() && itEpoch->second.toInt32() == nEpoch;
    if (!aRequest.mbSameEpoch)
        aRequest.mnSinceVersion = Version::Whole;
    return aRequest;
}

std::string answerResourceCommand(std::string_view rCommand,
                                  const drawinglayer::VectorResourceCache& rResources)
{
    const PartCommand eCommand = partCommandOf(rCommand);
    if (eCommand != PartCommand::Graphic && eCommand != PartCommand::Font)
        return {};

    const PartRequest aRequest = readPartRequest(rCommand, rResources.getEpoch());
    const bool bGraphic = eCommand == PartCommand::Graphic;
    // a picture of a scene, drawn at the size asked for
    if (auto aPicture = aRequest.maParameters.find(u"picture"_ustr);
        bGraphic && aPicture != aRequest.maParameters.end())
    {
        auto aNumber = [&aRequest](const OUString& rName, double fDefault)
        {
            auto aFound = aRequest.maParameters.find(rName);
            return aFound == aRequest.maParameters.end() ? fDefault : aFound->second.toDouble();
        };
        // the part of the scene, the whole one where none is named
        const basegfx::B2DRange aPart(aNumber(u"left"_ustr, 0.0), aNumber(u"top"_ustr, 0.0),
                                      aNumber(u"right"_ustr, 1.0), aNumber(u"bottom"_ustr, 1.0));
        return rResources.scenePictureAnswer(
            aPicture->second.toInt64(), sal_Int32(aNumber(u"width"_ustr, 0.0)),
            sal_Int32(aNumber(u"height"_ustr, 0.0)), aPart,
            std::clamp(aNumber(u"quality"_ustr, 1.0), 0.0, 1.0));
    }
    auto it = aRequest.maParameters.find(bGraphic ? u"checksum"_ustr : u"id"_ustr);
    if (it == aRequest.maParameters.end())
        return {};
    if (bGraphic)
        return rResources.graphicAnswer(it->second.toInt64());
    // The id of a font is the hash of its file, in hexadecimal.
    return rResources.fontAnswer(it->second.toUInt64(16));
}

bool answerPartCommand(std::string_view rCommand, drawinglayer::VectorResourceCache& rResources,
                       const std::function<void(const PartRequest&)>& rWritePart)
{
    if (partCommandOf(rCommand) != PartCommand::Primitives)
        return false;

    const PartRequest aRequest(readPartRequest(rCommand, rResources.getEpoch()));
    // a client that draws the 3D scenes itself says so with each request; the views that are
    // gone say nothing any more
    if (SfxViewShell* pViewShell = SfxViewShell::Current())
    {
        const auto aDraws = aRequest.maParameters.find(u"drawsscenes"_ustr);
        rResources.noteViewDrawsScenes(sal_Int32(pViewShell->GetViewShellId().get()),
                                       aDraws != aRequest.maParameters.end()
                                           && aDraws->second == "1");
        std::set<sal_Int32> aViewIds;
        for (SfxViewShell* pView = SfxViewShell::GetFirst(false); pView;
             pView = SfxViewShell::GetNext(*pView, false))
            aViewIds.insert(sal_Int32(pView->GetViewShellId().get()));
        rResources.keepViewsOnly(aViewIds);
    }

    rWritePart(aRequest);
    return true;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
