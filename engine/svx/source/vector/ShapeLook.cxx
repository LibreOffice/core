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

#include <svx/ShapeLook.hxx>

#include <drawinglayer/processor2d/Primitive2dJsonProcessor.hxx>
#include <osl/file.hxx>
#include <osl/module.hxx>
#include <rtl/strbuf.hxx>
#include <svl/style.hxx>
#include <svx/svdoashp.hxx>
#include <svx/svxids.hrc>

#include <libxml/xmlwriter.h>

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string_view>

namespace svx::vector
{
namespace
{
// when the libraries that make a shape and write how it looks were built, as the times they were
// last changed; a new build changes it, so looks kept from another build are not taken
OString shapeBuildOf(oslGenericFunction pMaker)
{
    // One entry per application library. The lock protects the map if two threads ask at once.
    static std::mutex aMutex;
    static std::map<oslGenericFunction, OString> aBuilds;
    std::scoped_lock aGuard(aMutex);
    const auto aKnown = aBuilds.find(pMaker);
    if (aKnown != aBuilds.end())
        return aKnown->second;

    const oslGenericFunction aInLibraries[] = {
        pMaker,
        reinterpret_cast<oslGenericFunction>(&SdrObjCustomShape::doConstructOrthogonal),
        reinterpret_cast<oslGenericFunction>(
            &drawinglayer::Primitive2dJsonProcessor::writeGraphicBase64),
    };
    std::set<OUString> aLibraries;
    for (oslGenericFunction pFunction : aInLibraries)
    {
        OUString aUrl;
        if (osl::Module::getUrlFromAddress(pFunction, aUrl))
            aLibraries.insert(aUrl);
    }
    OStringBuffer aTimes;
    for (const OUString& rUrl : aLibraries)
    {
        osl::DirectoryItem aItem;
        osl::FileStatus aStatus(osl_FileStatus_Mask_ModifyTime);
        if (osl::DirectoryItem::get(rUrl, aItem) != osl::FileBase::E_None
            || aItem.getFileStatus(aStatus) != osl::FileBase::E_None)
            continue;
        const TimeValue aTime(aStatus.getModifyTime());
        aTimes.append(OString::number(aTime.Seconds) + "." + OString::number(aTime.Nanosec) + " ");
    }
    return aBuilds.emplace(pMaker, aTimes.makeStringAndClear()).first->second;
}
}

std::optional<std::pair<sal_uInt16, OUString>> customShapeOf(std::u16string_view aCommand)
{
    static constexpr std::pair<std::u16string_view, sal_uInt16> aGroups[] = {
        { u"BasicShapes", SID_DRAWTBX_CS_BASIC },
        { u"SymbolShapes", SID_DRAWTBX_CS_SYMBOL },
        { u"ArrowShapes", SID_DRAWTBX_CS_ARROW },
        { u"StarShapes", SID_DRAWTBX_CS_STAR },
        { u"CalloutShapes", SID_DRAWTBX_CS_CALLOUT },
        { u"FlowChartShapes", SID_DRAWTBX_CS_FLOWCHART },
    };

    const size_t nDot = aCommand.find(u'.');
    if (nDot == std::u16string_view::npos)
        return std::nullopt;
    const auto pGroup = std::find_if(std::begin(aGroups), std::end(aGroups),
                                     [aGroup = aCommand.substr(0, nDot)](const auto& rGroup) {
                                         return rGroup.first == aGroup;
                                     });
    if (pGroup == std::end(aGroups))
        return std::nullopt;
    return std::make_pair(pGroup->second, OUString(aCommand.substr(nDot + 1)));
}

OString shapeStyleKeyOf(SfxStyleSheet* pStyle, oslGenericFunction pMaker)
{
    xmlBufferPtr pBuffer = xmlBufferCreate();
    xmlTextWriterPtr pWriter = xmlNewTextWriterMemory(pBuffer, 0);
    (void)xmlTextWriterStartDocument(pWriter, nullptr, nullptr, nullptr);
    for (const SfxItemSet* pSet = pStyle ? &pStyle->GetItemSet() : nullptr; pSet;
         pSet = pSet->GetParent())
        pSet->dumpAsXml(pWriter);
    (void)xmlTextWriterEndDocument(pWriter);
    xmlFreeTextWriter(pWriter);
    OString aDump(reinterpret_cast<const char*>(xmlBufferContent(pBuffer)));
    xmlBufferFree(pBuffer);

    // the items name their place in memory, which differs from run to run
    OStringBuffer aKeyed(aDump.getLength());
    for (sal_Int32 nAt = 0; nAt < aDump.getLength();)
    {
        const sal_Int32 nPointer = aDump.indexOf(" ptr=\"", nAt);
        const sal_Int32 nEnd = nPointer < 0 ? -1 : aDump.indexOf('"', nPointer + 6);
        if (nEnd < 0)
        {
            aKeyed.append(aDump.subView(nAt));
            break;
        }
        aKeyed.append(aDump.subView(nAt, nPointer - nAt));
        nAt = nEnd + 1;
    }

    aKeyed.append(shapeBuildOf(pMaker));
    // the key only tells one set of attributes from another, so a plain hash of 64 bits makes it,
    // computed in this process without the security library
    const size_t nHash(
        std::hash<std::string_view>()(std::string_view(aKeyed.getStr(), aKeyed.getLength())));
    return OString::number(static_cast<sal_uInt64>(nHash), 16);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
