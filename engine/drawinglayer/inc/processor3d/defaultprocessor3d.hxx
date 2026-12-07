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

#pragma once

#include <drawinglayer/processor3d/baseprocessor3d.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/color/bcolormodifier.hxx>
#include <basegfx/polygon/b3dpolypolygon.hxx>
#include <basegfx/color/bcolor.hxx>
#include <vector>

// predefines

namespace basegfx {
    class B3DPolygon;
    class B3DPolyPolygon;
}

namespace drawinglayer::attribute {
    class SdrSceneAttribute;
    class SdrLightingAttribute;
    class MaterialAttribute3D;
}

namespace drawinglayer::primitive3d {
    class PolygonHairlinePrimitive3D;
    class PolyPolygonMaterialPrimitive3D;
    class GradientTexturePrimitive3D;
    class HatchTexturePrimitive3D;
    class BitmapTexturePrimitive3D;
    class TransformPrimitive3D;
    class ModifiedColorPrimitive3D;
}

namespace drawinglayer::texture {
    class GeoTexSvx;
}


namespace drawinglayer::processor3d
    {
        /** DefaultProcessor3D class

            This processor renders all fed primitives to a 2D raster where for all
            primitives the two basic methods rasterconvertB3DPolygon for hairlines and
            rasterconvertB3DPolyPolygon for filled geometry is called. It is a baseclass to
            e.g. base a Z-Buffer supported renderer on the 3D primitive processing.
         */
        class DefaultProcessor3D : public BaseProcessor3D
        {
        public:
            /// a filled polygon of the 3D content made ready to be drawn: in view coordinates,
            /// with the normals or the colors its shade mode needs, the color of the whole
            /// polygon before the color modifiers and the 2D range it covers. mbPainted is false
            /// for one that is not drawn at all, as it lies outside or shows its back
            struct PreparedFill
            {
                basegfx::B3DPolyPolygon maFill;
                basegfx::BColor maObjectColor;
                basegfx::B2DRange maRange;
                bool mbPainted = false;
            };

            /// the filled polygons a walk of the 3D content meets, made ready in slices: the
            /// n-th one met lies in slice n % size at index n / size. A slice holds only the
            /// polygons it was made ready for
            using PreparedFills = std::vector<std::vector<PreparedFill>>;

        protected:
            /// read-only scene infos (normal handling, etc...)
            const attribute::SdrSceneAttribute&                 mrSdrSceneAttribute;

            /// read-only light infos (lights, etc...)
            const attribute::SdrLightingAttribute&              mrSdrLightingAttribute;

            /// renderer range. Need to be correctly set by the derived implementations
            /// normally the (0, 0, W, H) range from mpBZPixelRaster
            basegfx::B2DRange                                   maRasterRange;

            /// how far beside its geometry a hairline gets drawn, in the units of maRasterRange
            double                                              mfHairlineReach = 0.0;

            /// the modifiedColorPrimitive stack
            basegfx::BColorModifierStack                        maBColorModifierStack;

            /// the current active texture
            std::shared_ptr< texture::GeoTexSvx >             mpGeoTexSvx;

            /// the current active transparence texture
            std::shared_ptr< texture::GeoTexSvx >             mpTransparenceGeoTexSvx;

            /// counter for entered transparence textures
            sal_uInt32                                          mnTransparenceCounter;

            bool                                                mbModulate : 1;
            bool                                                mbFilter : 1;
            bool                                                mbSimpleTextureActive : 1;

            /// where a walk only makes filled polygons ready: the fills, and the slice of them
            /// this walk makes ready; nothing is drawn then
            PreparedFills*                                      mpPreparing = nullptr;
            size_t                                              mnPreparingSlice = 0;

            /// where a walk draws the filled polygons made ready before instead of making them
            const PreparedFills*                                mpPrepared = nullptr;

            /// how many filled polygons the walk met so far
            mutable size_t                                      mnFillsMet = 0;

            /// the filled polygons of one part of the content, made ready together with that part
            /// and not counted with all the others: where a walk makes them ready, and where it
            /// draws them from, with how many of them it met so far
            std::vector<PreparedFill>*                          mpGroupPreparing = nullptr;
            const std::vector<PreparedFill>*                    mpGroupPrepared = nullptr;
            mutable size_t                                      mnGroupFillsMet = 0;

            /// makes rFill ready, as far as it lies in rCullRange
            void prepareFill(const primitive3d::PolyPolygonMaterialPrimitive3D& rPrimitive,
                             const basegfx::B2DRange& rCullRange, PreparedFill& rFill) const;

            /// lets the walk only make the filled polygons of slice nSlice ready in rFills, of
            /// as many slices as rFills has, and draw nothing
            void prepareFillsInto(PreparedFills& rFills, size_t nSlice)
            {
                mpPreparing = &rFills;
                mnPreparingSlice = nSlice;
            }

            /// lets the walk draw the filled polygons from rFills, made ready by walks of the
            /// same content with the same view
            void drawPreparedFills(const PreparedFills& rFills) { mpPrepared = &rFills; }


            // rendering support

            void impRenderGradientTexturePrimitive3D(const primitive3d::GradientTexturePrimitive3D& rPrimitive, bool bTransparence);
            void impRenderHatchTexturePrimitive3D(const primitive3d::HatchTexturePrimitive3D& rPrimitive);
            void impRenderBitmapTexturePrimitive3D(const primitive3d::BitmapTexturePrimitive3D& rPrimitive);
            void impRenderModifiedColorPrimitive3D(const primitive3d::ModifiedColorPrimitive3D& rModifiedCandidate);
            void impRenderPolygonHairlinePrimitive3D(const primitive3d::PolygonHairlinePrimitive3D& rPrimitive) const;
            void impRenderPolyPolygonMaterialPrimitive3D(const primitive3d::PolyPolygonMaterialPrimitive3D& rPrimitive) const;
            void impRenderTransformPrimitive3D(const primitive3d::TransformPrimitive3D& rTransformCandidate);


            // rasterconversions for filled and non-filled polygons. These NEED to be
            // implemented from derivations

            virtual void rasterconvertB3DPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolygon& rHairline) const = 0;
            virtual void rasterconvertB3DPolyPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolyPolygon& rFill) const = 0;

            // the processing method for a single, known primitive
            virtual void processBasePrimitive3D(const primitive3d::BasePrimitive3D& rBasePrimitive) override;

        public:
            DefaultProcessor3D(
                const geometry::ViewInformation3D& rViewInformation,
                const attribute::SdrSceneAttribute& rSdrSceneAttribute,
                const attribute::SdrLightingAttribute& rSdrLightingAttribute);
            virtual ~DefaultProcessor3D() override;

            /// data read access
            const attribute::SdrSceneAttribute& getSdrSceneAttribute() const { return mrSdrSceneAttribute; }
            const attribute::SdrLightingAttribute& getSdrLightingAttribute() const { return mrSdrLightingAttribute; }

            /// data read access renderer stuff
            const basegfx::BColorModifierStack& getBColorModifierStack() const { return maBColorModifierStack; }
            const std::shared_ptr< texture::GeoTexSvx >& getGeoTexSvx() const { return mpGeoTexSvx; }
            const std::shared_ptr< texture::GeoTexSvx >& getTransparenceGeoTexSvx() const { return mpTransparenceGeoTexSvx; }
            sal_uInt32 getTransparenceCounter() const { return mnTransparenceCounter; }
            bool getModulate() const { return mbModulate; }
            bool getFilter() const { return mbFilter; }
            bool getSimpleTextureActive() const { return mbSimpleTextureActive; }
        };

} // end of namespace drawinglayer::processor3d


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
