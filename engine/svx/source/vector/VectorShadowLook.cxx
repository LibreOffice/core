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

#include "VectorShadowLook.hxx"

#include <basegfx/color/bcolor.hxx>
#include <basegfx/vector/b2dvector.hxx>
#include <docmodel/theme/RectangleAlignment.hxx>
#include <drawinglayer/attribute/sdrshadowattribute.hxx>
#include <o3tl/unit_conversion.hxx>
#include <tools/color.hxx>
#include <tools/json_writer.hxx>

namespace svx::vector
{
namespace
{
constexpr double constTwipsPerUnit = o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip);

/// the point a shadow is scaled around, as shares of the object's width and height, as
/// getShadowScaleOriginOffset places it
std::pair<double, double> shareOf(model::RectangleAlignment eAlignment)
{
    switch (eAlignment)
    {
        case model::RectangleAlignment::Top:
            return { 0.5, 0.0 };
        case model::RectangleAlignment::TopRight:
            return { 1.0, 0.0 };
        case model::RectangleAlignment::Left:
            return { 0.0, 0.5 };
        case model::RectangleAlignment::Center:
            return { 0.5, 0.5 };
        case model::RectangleAlignment::Right:
            return { 1.0, 0.5 };
        case model::RectangleAlignment::BottomLeft:
            return { 0.0, 1.0 };
        case model::RectangleAlignment::Bottom:
            return { 0.5, 1.0 };
        case model::RectangleAlignment::BottomRight:
            return { 1.0, 1.0 };
        default:
            break;
    }
    return { 0.0, 0.0 };
}
}

void writeShadowLook(tools::JsonWriter& rWriter, std::string_view aName,
                     const drawinglayer::attribute::SdrShadowAttribute& rShadow)
{
    auto aShadow = rWriter.startNode(aName);
    rWriter.put("color",
                rtl::Concat2View("#" + Color(rShadow.getColor()).AsRGBHexString().toUtf8()));
    rWriter.put("offsetX", rShadow.getOffset().getX() * constTwipsPerUnit);
    rWriter.put("offsetY", rShadow.getOffset().getY() * constTwipsPerUnit);
    if (rShadow.getTransparence() > 0.0)
        rWriter.put("transparence", rShadow.getTransparence());
    if (rShadow.getBlur())
        rWriter.put("blur", rShadow.getBlur() * constTwipsPerUnit);
    // the size is in thousandths of a percent, 100000 for the size of the object
    if (rShadow.getSize().getX() != 100000)
    {
        rWriter.put("sizeX", rShadow.getSize().getX() * 0.00001);
        rWriter.put("sizeY", rShadow.getSize().getY() * 0.00001);
        const auto [fAlignX, fAlignY] = shareOf(rShadow.getAlignment());
        rWriter.put("alignX", fAlignX);
        rWriter.put("alignY", fAlignY);
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
