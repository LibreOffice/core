/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <drawinglayer/primitive2d/mediaprimitive2d.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <drawinglayer/primitive2d/PolyPolygonColorPrimitive2D.hxx>
#include <algorithm>
#include <utility>
#include <vcl/GraphicObject.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/checksum.hxx>
#include <drawinglayer/primitive2d/graphicprimitive2d.hxx>
#include <drawinglayer/primitive2d/groupprimitive2d.hxx>
#include <drawinglayer/primitive2d/hiddengeometryprimitive2d.hxx>
#include <drawinglayer/primitive2d/drawinglayer_primitivetypes2d.hxx>


namespace drawinglayer::primitive2d
{
        namespace {
            // A media object without a captured frame - no player available, or nothing to
            // grab a frame from - falls back to one of these two fixed-size icons (see
            // avmedia/inc/bitmaps.hlst). Unlike a real captured video frame, such an icon
            // must not be stretched across an arbitrarily large media shape, or it turns
            // into a blurry smear.
            bool isGenericMediaPlaceholder(const Graphic& rGraphic)
            {
                if (GraphicType::Bitmap != rGraphic.GetType())
                    return false;

                static const BitmapChecksum nEmptyLogoChecksum(
                    Graphic(Bitmap(u"avmedia/res/play-placeholder.svg"_ustr)).GetChecksum());
                static const BitmapChecksum nAudioLogoChecksum(
                    Graphic(Bitmap(u"avmedia/res/avaudiologo.png"_ustr)).GetChecksum());

                const BitmapChecksum nChecksum(rGraphic.GetChecksum());
                return nChecksum == nEmptyLogoChecksum || nChecksum == nAudioLogoChecksum;
            }

            // Media with sound only stands as a bar the shape of an audio player (see
            // avmedia/inc/bitmaps.hlst).
            bool isAudioPlaceholder(const Graphic& rGraphic)
            {
                if (GraphicType::Bitmap != rGraphic.GetType())
                    return false;

                static const BitmapChecksum nAudioPlaceholderChecksum(
                    Graphic(Bitmap(u"avmedia/res/audio-placeholder.svg"_ustr)).GetChecksum());
                return rGraphic.GetChecksum() == nAudioPlaceholderChecksum;
            }

            // As large as fits in the shape, centered, keeping the shape of the bitmap.
            basegfx::B2DHomMatrix createFittedTransform(
                const basegfx::B2DHomMatrix& rShapeTransform, const Size& rBitmapSizePixel)
            {
                basegfx::B2DRange aShapeRange(0.0, 0.0, 1.0, 1.0);
                aShapeRange.transform(rShapeTransform);

                const double fAspect(rBitmapSizePixel.getHeight()
                    ? static_cast<double>(rBitmapSizePixel.getWidth()) / rBitmapSizePixel.getHeight()
                    : 1.0);

                double fWidth(aShapeRange.getWidth());
                double fHeight(fWidth / fAspect);
                if (fHeight > aShapeRange.getHeight())
                {
                    fHeight = aShapeRange.getHeight();
                    fWidth = fHeight * fAspect;
                }

                basegfx::B2DHomMatrix aTransform;
                aTransform.scale(fWidth, fHeight);
                aTransform.translate(
                    aShapeRange.getCenterX() - fWidth * 0.5,
                    aShapeRange.getCenterY() - fHeight * 0.5);
                return aTransform;
            }

            // The icon takes this share of the shorter side of the shape, so it follows the frame.
            constexpr double fIconShapeShare(0.25);

            // The sizes it is held between, in the shape's own logic unit: 8 mm and 1.7 cm, which
            // are about 30 and 64 pixels at 100 percent zoom.
            constexpr double fIconMinimumSize(800.0);
            constexpr double fIconMaximumSize(1700.0);

            // Centered, aspect-preserving, and never larger than the shape that holds it.
            basegfx::B2DHomMatrix createPlaceholderIconTransform(
                const basegfx::B2DHomMatrix& rShapeTransform, const Size& rBitmapSizePixel)
            {
                basegfx::B2DRange aShapeRange(0.0, 0.0, 1.0, 1.0);
                aShapeRange.transform(rShapeTransform);

                const double fAspect(rBitmapSizePixel.getHeight()
                    ? static_cast<double>(rBitmapSizePixel.getWidth()) / rBitmapSizePixel.getHeight()
                    : 1.0);

                const double fShorterSide(std::min(aShapeRange.getWidth(), aShapeRange.getHeight()));

                double fHeight(std::min(fShorterSide,
                    std::clamp(fIconShapeShare * fShorterSide, fIconMinimumSize, fIconMaximumSize)));
                double fWidth(fHeight * fAspect);

                if (fWidth > aShapeRange.getWidth())
                {
                    fWidth = aShapeRange.getWidth();
                    fHeight = fAspect > 0.0 ? fWidth / fAspect : fWidth;
                }

                basegfx::B2DHomMatrix aTransform;
                aTransform.scale(fWidth, fHeight);
                aTransform.translate(
                    aShapeRange.getCenterX() - fWidth * 0.5,
                    aShapeRange.getCenterY() - fHeight * 0.5);
                return aTransform;
            }
        }

        Primitive2DReference MediaPrimitive2D::create2DDecomposition(const geometry::ViewInformation2D& /*rViewInformation*/) const
        {
            basegfx::B2DPolygon aBackgroundPolygon(basegfx::utils::createUnitPolygon());
            aBackgroundPolygon.transform(getTransform());

            // The audio placeholder is a whole bar of its own, so it has no background and no
            // frame border. The shape still takes clicks all over.
            if (isAudioPlaceholder(maSnapshot))
            {
                Primitive2DContainer aHitArea{ new PolyPolygonColorPrimitive2D(
                    basegfx::B2DPolyPolygon(aBackgroundPolygon), getBackgroundColor()) };
                return new GroupPrimitive2D(Primitive2DContainer{
                    new HiddenGeometryPrimitive2D(std::move(aHitArea)),
                    new GraphicPrimitive2D(
                        createFittedTransform(getTransform(), maSnapshot.GetSizePixel()),
                        GraphicObject(maSnapshot), GraphicAttr()) });
            }

            Primitive2DContainer xRetval;
            xRetval.resize(1);

            // A generic media placeholder has only a dark background and a small centered
            // fallback icon.
            const bool bIsGenericPlaceholder(isGenericMediaPlaceholder(maSnapshot));

            // create background object
            const Primitive2DReference xRefBackground(
                new PolyPolygonColorPrimitive2D(
                    basegfx::B2DPolyPolygon(aBackgroundPolygon),
                    getBackgroundColor()));
            xRetval[0] = xRefBackground;

            if(GraphicType::Bitmap == maSnapshot.GetType() || GraphicType::GdiMetafile == maSnapshot.GetType())
            {
                const GraphicObject aGraphicObject(maSnapshot);
                const GraphicAttr aGraphicAttr;
                xRetval.resize(2);

                if (bIsGenericPlaceholder)
                {
                    xRetval[1] = new GraphicPrimitive2D(
                        createPlaceholderIconTransform(getTransform(), maSnapshot.GetSizePixel()),
                        aGraphicObject, aGraphicAttr);
                }
                else
                {
                    xRetval[1] = new GraphicPrimitive2D(getTransform(), aGraphicObject, aGraphicAttr);
                }
            }

            return new GroupPrimitive2D(std::move(xRetval));
        }

        MediaPrimitive2D::MediaPrimitive2D(
            basegfx::B2DHomMatrix aTransform,
            OUString aURL,
            const basegfx::BColor& rBackgroundColor,
            Graphic aSnapshot)
        :   maTransform(std::move(aTransform)),
            maURL(std::move(aURL)),
            maBackgroundColor(rBackgroundColor),
            maSnapshot(std::move(aSnapshot))
        {
        }

        bool MediaPrimitive2D::operator==(const BasePrimitive2D& rPrimitive) const
        {
            if(BufferedDecompositionPrimitive2D::operator==(rPrimitive))
            {
                const MediaPrimitive2D& rCompare = static_cast<const MediaPrimitive2D&>(rPrimitive);

                return (getTransform() == rCompare.getTransform()
                    && maURL == rCompare.maURL
                    && getBackgroundColor() == rCompare.getBackgroundColor()
                    && maSnapshot == rCompare.maSnapshot);
            }

            return false;
        }

        basegfx::B2DRange MediaPrimitive2D::getB2DRange(const geometry::ViewInformation2D& /*rViewInformation*/) const
        {
            basegfx::B2DRange aRetval(0.0, 0.0, 1.0, 1.0);
            aRetval.transform(getTransform());
            return aRetval;
        }

        // provide unique ID
        sal_uInt32 MediaPrimitive2D::getPrimitive2DID() const
        {
            return PRIMITIVE2D_ID_MEDIAPRIMITIVE2D;
        }

} // end of namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
