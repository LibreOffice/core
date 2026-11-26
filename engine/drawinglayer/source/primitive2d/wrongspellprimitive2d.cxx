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

#include <drawinglayer/primitive2d/wrongspellprimitive2d.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/curve/b2dcubicbezier.hxx>
#include <drawinglayer/primitive2d/PolygonHairlinePrimitive2D.hxx>
#include <drawinglayer/primitive2d/drawinglayer_primitivetypes2d.hxx>
#include <cmath>
#include <optional>
#include <utility>


namespace drawinglayer::primitive2d
{
namespace
{
        /// The line a wave runs along, from its start to its stop, and the length of one wave.
        struct WaveLine
        {
            basegfx::B2DPoint maStart;
            basegfx::B2DPoint maStop;
            double mfWaveLength;
        };

        /// The line of the wave for a discrete unit, or nothing when no wave is drawn.
        std::optional<WaveLine> waveLineOf(const WrongSpellPrimitive2D& rPrimitive, double fDiscreteUnit)
        {
            if (basegfx::fTools::equalZero(fDiscreteUnit))
                return std::nullopt;

            if (basegfx::fTools::lessOrEqual(rPrimitive.getStop(), rPrimitive.getStart()))
            {
                // stop smaller or equal to start, done
                return std::nullopt;
            }

            // get the font height (part of scale), so decompose the matrix
            basegfx::B2DVector aScale, aTranslate;
            double fRotate, fShearX;
            rPrimitive.getTransformation().decompose(aScale, aTranslate, fRotate, fShearX);

            constexpr double constMinimumFontHeight(5.0);
            if (aScale.getY() / fDiscreteUnit < constMinimumFontHeight)
            {
                // font height smaller constMinimumFontHeight pixels -> decompose to empty
                return std::nullopt;
            }

            // calculate distances based on a static default (to allow testing in debugger)
            static const double fDefaultDistance(0.03);
            const double fFontHeight(aScale.getY());
            const double fUnderlineDistance(fFontHeight * fDefaultDistance);

            // the Y-distance needs to be relative to FontHeight since the points get
            // transformed with the transformation containing that scale already.
            const double fRelativeUnderlineDistance(basegfx::fTools::equalZero(aScale.getY()) ? 0.0 : fUnderlineDistance / aScale.getY());

            // get start/stop positions and WaveLength, base all calculations for discrete
            // waveline on these initial values
            WaveLine aLine{
                rPrimitive.getTransformation() * basegfx::B2DPoint(rPrimitive.getStart(), fRelativeUnderlineDistance),
                rPrimitive.getTransformation() * basegfx::B2DPoint(rPrimitive.getStop(), fRelativeUnderlineDistance),
                fDiscreteUnit * 8 };

            // tdf#169112 prevent us from creating enormous polygons
            const double fLength(basegfx::B2DVector(aLine.maStop - aLine.maStart).getLength());
            if (fLength == 0 || aLine.mfWaveLength == 0 || (fLength / aLine.mfWaveLength) > 1024)
                return std::nullopt;

            return aLine;
        }
}

        Primitive2DReference WrongSpellPrimitive2D::create2DDecomposition(const geometry::ViewInformation2D& /*rViewInformation*/) const
        {
            // This *was* a view-independent primitive before (see before this commit),
            // but was never really used, but handled in various processors anyways.
            // Since the current VCL primitive renderer and it's functions used in
            // VCL do render this always in one discrete pixel size I decided to
            // adapt this primitive to do that, too, but - due to being a primitive -
            // with the correct invalidate/hit-ranges etc.
            // I use here DiscreteMetricDependentPrimitive2D which already implements
            // buffering and providing the discrete size using 'getDiscreteUnit()' plus
            // the needed updates to buffering, what makes the rest simple.
            // NOTE: If one day the (in my opinion) also good looking view-independent
            // version should be needed again, just revert this change
            const std::optional<WaveLine> oLine(waveLineOf(*this, getDiscreteUnit()));
            if (!oLine)
                return nullptr;

            basegfx::B2DPoint aStart(oLine->maStart);
            const double fWaveLength(oLine->mfWaveLength);

            // get pre-calculated vector and controlPoint for one wave segment
            basegfx::B2DVector aVector(oLine->maStop - aStart);
            double fLength(aVector.getLength());
            aVector.normalize();
            basegfx::B2DVector aControl(basegfx::getPerpendicular(aVector));
            aVector *= fWaveLength;
            aControl = aControl * (fWaveLength * 0.5) + aVector * 0.5;

            // create geometry
            basegfx::B2DPolygon aWave;
            aWave.append(aStart);

            while (fLength > fWaveLength)
            {
                // one WaveSegment per WaveLength
                basegfx::B2DPoint aNew(aStart + aVector);
                aWave.appendBezierSegment(
                    aStart + aControl,
                    aNew - aControl,
                    aNew);
                aStart = aNew;
                fLength -= fWaveLength;
            }

            if (fLength > fWaveLength * 0.2)
            {
                // if rest is more than 20% of WaveLength, create
                // remaining snippet and add it
                basegfx::B2DPoint aNew(aStart + aVector);
                basegfx::B2DCubicBezier aRest(
                    aStart,
                    aStart + aControl,
                    aNew - aControl,
                    aNew);
                aRest = aRest.snippet(0.0, fLength/fWaveLength);
                aWave.appendBezierSegment(
                    aRest.getControlPointA(),
                    aRest.getControlPointB(),
                    aRest.getEndPoint());
            }

            // create & return primitive
            return new PolygonHairlinePrimitive2D(
                std::move(aWave),
                getColor());
        }

        WrongSpellPrimitive2D::WrongSpellPrimitive2D(
            basegfx::B2DHomMatrix aTransformation,
            double fStart,
            double fStop,
            const basegfx::BColor& rColor)
        :   DiscreteMetricDependentPrimitive2D(),
            maTransformation(std::move(aTransformation)),
            mfStart(fStart),
            mfStop(fStop),
            maColor(rColor)
        {
        }

        bool WrongSpellPrimitive2D::operator==(const BasePrimitive2D& rPrimitive) const
        {
            if(DiscreteMetricDependentPrimitive2D::operator==(rPrimitive))
            {
                const WrongSpellPrimitive2D& rCompare = static_cast<const WrongSpellPrimitive2D&>(rPrimitive);

                return (getTransformation() == rCompare.getTransformation()
                    && getStart() == rCompare.getStart()
                    && getStop() == rCompare.getStop()
                    && getColor() == rCompare.getColor());
            }

            return false;
        }

        basegfx::B2DRange WrongSpellPrimitive2D::getB2DRange(const geometry::ViewInformation2D& rViewInformation) const
        {
            const std::optional<WaveLine> oLine(waveLineOf(*this, discreteUnitOf(rViewInformation)));
            if (!oLine)
                return basegfx::B2DRange();

            // Each wave segment is a Bezier curve whose control points lie half a wave length to
            // either side of the line. Such a curve turns at a distance of 1 / (2 * sqrt(3)) of
            // that from the line, so the wave stays inside the band of this half width around its
            // line.
            const double fHalfWidth(oLine->mfWaveLength * 0.5 / (2.0 * std::sqrt(3.0)));
            basegfx::B2DVector aAlong(oLine->maStop - oLine->maStart);
            aAlong.normalize();
            const basegfx::B2DVector aSide(basegfx::getPerpendicular(aAlong) * fHalfWidth);

            // The wave begins at the start. Its last segment is a whole segment cut at the curve
            // parameter r, the rest of the line in wave lengths, and the cut segment reaches
            // r * (r - 0.5) * (r - 1) of a wave length past the stop. That is at most sqrt(3) / 36
            // of a wave length, at r = (3 - sqrt(3)) / 6, which is a third of the half width, so
            // the band runs that far past the stop.
            const basegfx::B2DPoint aBandStop(oLine->maStop + aAlong * (fHalfWidth / 3.0));

            basegfx::B2DPolygon aBand;
            aBand.append(oLine->maStart + aSide);
            aBand.append(aBandStop + aSide);
            aBand.append(aBandStop - aSide);
            aBand.append(oLine->maStart - aSide);
            aBand.setClosed(true);

            // The wave is drawn as a hairline, so the range of the band grows by half a hairline
            // width for the view, as the range of a hairline does.
            const rtl::Reference<PolygonHairlinePrimitive2D> xBand(
                new PolygonHairlinePrimitive2D(std::move(aBand), getColor()));
            return xBand->getB2DRange(rViewInformation);
        }

        // provide unique ID
        sal_uInt32 WrongSpellPrimitive2D::getPrimitive2DID() const
        {
            return PRIMITIVE2D_ID_WRONGSPELLPRIMITIVE2D;
        }

} // end of namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
