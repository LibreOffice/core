/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#include <vcl/GraphicLoader.hxx>

#include <com/sun/star/awt/XWindow.hpp>
#include <tools/stream.hxx>
#include <sal/log.hxx>
#include <tools/urlobj.hxx>
#include <unotools/ucbstreamhelper.hxx>
#include <vcl/graph.hxx>
#include <vcl/graphicfilter.hxx>
#include <vcl/weld/Window.hxx>

using namespace css;

namespace vcl::graphic
{
Graphic loadFromURL(OUString const& rURL, weld::Window* pParentWin)
{
    Graphic aGraphic;

    // Internal schemes are not followed.
    if (INetURLObject(rURL).IsExoticProtocol())
    {
        SAL_WARN("vcl", "Ignore exotic protocol: " << rURL);
        return aGraphic;
    }

    std::unique_ptr<SvStream> pInputStream = utl::UcbStreamHelper::CreateStream(
        rURL, StreamMode::READ, pParentWin ? pParentWin->GetXWindow() : nullptr);

    if (pInputStream)
    {
        GraphicFilter& rFilter = GraphicFilter::GetGraphicFilter();

        ErrCode nError
            = rFilter.ImportGraphic(aGraphic, rURL, *pInputStream, GRFILTER_FORMAT_DONTKNOW,
                                    nullptr, GraphicFilterImportFlags::NONE);
        if (nError != ERRCODE_NONE || aGraphic.GetType() == GraphicType::NONE)
            return Graphic();
    }

    return aGraphic;
}

Graphic loadUnloadedFromURL(OUString const& rURL, weld::Window* pParentWin)
{
    // Internal schemes are not followed
    if (INetURLObject(rURL).IsExoticProtocol())
    {
        SAL_WARN("vcl", "Ignore exotic protocol: " << rURL);
        return Graphic();
    }

    std::unique_ptr<SvStream> pInputStream = utl::UcbStreamHelper::CreateStream(
        rURL, StreamMode::READ, pParentWin ? pParentWin->GetXWindow() : nullptr);

    if (pInputStream)
    {
        // tdf#149508 - avoid decoding the graphic until it is actually needed
        Graphic aGraphic = GraphicFilter::GetGraphicFilter().ImportUnloadedGraphic(*pInputStream);
        if (!aGraphic.IsNone())
            return aGraphic;
    }

    // Fall back to the regular import if the graphic could not be imported as unloaded
    return loadFromURL(rURL, pParentWin);
}
} // end vcl::graphic

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
