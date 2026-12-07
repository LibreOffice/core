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

#include <processor3d/defaultprocessor3d.hxx>
#include <basegfx/matrix/b3dhommatrix.hxx>
#include <memory>
#include <vector>

namespace basegfx {
    class BZPixelRaster;
}

namespace drawinglayer::attribute {
        class SdrSceneAttribute;
        class SdrLightingAttribute;
}


class ZBufferRasterConverter3D;
class RasterPrimitive3D;
struct RoundTube3D;

namespace drawinglayer::primitive3d {
        class PolygonTubePrimitive3D;
}

namespace drawinglayer::processor3d
    {
        /**
            This 3D renderer derived from DefaultProcessor3D renders all fed primitives to a 2D
            raster bitmap using a Z-Buffer based approach. It is able to supersample and to handle
            transparent content.
         */
        class ZBufferProcessor3D final : public DefaultProcessor3D
        {
        public:
            /// a tube of the 3D content made ready to be drawn: round, or empty where it is left
            /// to its polygons, which are then made ready with it
            struct PreparedTube
            {
                std::shared_ptr<RoundTube3D> mpRoundTube;
                std::vector<PreparedFill> maFills;
            };

            /// the filled polygons and the tubes a walk of the 3D content meets, made ready in
            /// slices as the filled polygons alone are; the tubes are counted apart from them
            struct PreparedScene
            {
                PreparedFills maFills;
                std::vector<std::vector<PreparedTube>> maTubes;

                explicit PreparedScene(size_t nSlices)
                    : maFills(nSlices)
                    , maTubes(nSlices)
                {
                }
            };

        private:
            /// inverse of EyeToView for rasterconversion with evtl. Phong shading
            basegfx::B3DHomMatrix maInvEyeToView;

            /// The raster converter for Z-Buffer
            std::unique_ptr<ZBufferRasterConverter3D> mpZBufferRasterConverter3D;

            /// the raster we draw into, the same one the raster converter fills
            basegfx::BZPixelRaster& mrBZPixelRaster;

            /*  AA value. Defines how many oversamples will be used in X and Y. Values 0, 1
                will switch it off while e.g. 2 will use 2x2 pixels for each pixel to create
              */
            sal_uInt16 mnAntiAlialize;

            /*  remembered RasterPrimitive3D's which need to be painted back to front
                for transparent 3D parts
             */
            mutable std::vector< RasterPrimitive3D > maRasterPrimitive3Ds;

            sal_uInt32 mnStartLine;
            sal_uInt32 mnStopLine;

            /// the tubes a walk only makes ready, or draws from, and how many tubes it met so far
            std::vector<std::vector<PreparedTube>>* mpPreparingTubes = nullptr;
            const std::vector<std::vector<PreparedTube>>* mpPreparedTubes = nullptr;
            size_t mnTubesMet = 0;

            // rasterconversions for filled and non-filled polygons

            virtual void rasterconvertB3DPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolygon& rHairline) const override;
            virtual void rasterconvertB3DPolyPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolyPolygon& rFill) const override;

            // the tube ready to be drawn round with a ray per pixel, of the given opacity; empty
            // where it is left to its polygons
            std::shared_ptr<RoundTube3D> prepareRoundTube(const primitive3d::PolygonTubePrimitive3D& rTube, double fOpacity) const;
            template <class Target> void drawRoundTubeTo(const RoundTube3D& rTube, size_t nFirstPiece, size_t nEndPiece, Target& rTarget) const;
            void drawRoundTube(const RoundTube3D& rTube, size_t nFirstPiece, size_t nEndPiece) const;

            /// draws rTube round where it can, else as its polygons; or only makes it ready
            void processTube(const primitive3d::PolygonTubePrimitive3D& rTube, double fOpacity);

            virtual void processBasePrimitive3D(const primitive3d::BasePrimitive3D& rBasePrimitive) override;

        public:
            ZBufferProcessor3D(
                const geometry::ViewInformation3D& rViewInformation3D,
                const attribute::SdrSceneAttribute& rSdrSceneAttribute,
                const attribute::SdrLightingAttribute& rSdrLightingAttribute,
                const basegfx::B2DRange& rVisiblePart,
                sal_uInt16 nAntiAlialize,
                double fFullViewSizeX,
                double fFullViewSizeY,
                basegfx::BZPixelRaster& rBZPixelRaster,
                sal_uInt32 nStartLine,
                sal_uInt32 nStopLine);
            virtual ~ZBufferProcessor3D() override;

            void finish();

            /// lets the walk only make slice nSlice of rScene ready and draw nothing
            void prepareInto(PreparedScene& rScene, size_t nSlice)
            {
                prepareFillsInto(rScene.maFills, nSlice);
                mpPreparingTubes = &rScene.maTubes;
            }

            /// lets the walk draw from rScene, made ready by walks of the same content with the
            /// same view
            void drawPrepared(const PreparedScene& rScene)
            {
                drawPreparedFills(rScene.maFills);
                mpPreparedTubes = &rScene.maTubes;
            }
        };

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
