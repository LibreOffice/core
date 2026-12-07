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

#include <processor3d/zbufferprocessor3d.hxx>
#include <primitive3d/polygontubeprimitive3d.hxx>
#include <drawinglayer/primitive3d/drawinglayer_primitivetypes3d.hxx>
#include <com/sun/star/drawing/LineCap.hpp>
#include <basegfx/raster/bzpixelraster.hxx>
#include <basegfx/raster/rasterconvert3d.hxx>
#include <drawinglayer/attribute/materialattribute3d.hxx>
#include <texture/texture.hxx>
#include <basegfx/polygon/b3dpolygon.hxx>
#include <basegfx/polygon/b3dpolypolygon.hxx>
#include <basegfx/polygon/b3dpolygontools.hxx>
#include <basegfx/polygon/b3dpolypolygontools.hxx>
#include <basegfx/range/b3drange.hxx>
#include <drawinglayer/attribute/sdrlightingattribute3d.hxx>
#include <o3tl/safeint.hxx>
#include <svtools/optionsdrawinglayer.hxx>
#include <utility>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

using namespace com::sun::star;

namespace
{
// mixes a color of the opacity nOpacity (1 to 254) into a pixel
void blendPixel(basegfx::BPixel& rDest, const basegfx::BColor& rColor, sal_uInt16 nOpacity)
{
    if(rDest.getAlpha())
    {
        // mix new color by using
        // color' = color * (1 - opacity) + newcolor * opacity
        const sal_uInt16 nTransparence(255 - nOpacity);
        rDest.setRed(static_cast<sal_uInt8>(((rDest.getRed() * nTransparence) + (static_cast<sal_uInt16>(255.0 * rColor.getRed()) * nOpacity)) >> 8));
        rDest.setGreen(static_cast<sal_uInt8>(((rDest.getGreen() * nTransparence) + (static_cast<sal_uInt16>(255.0 * rColor.getGreen()) * nOpacity)) >> 8));
        rDest.setBlue(static_cast<sal_uInt8>(((rDest.getBlue() * nTransparence) + (static_cast<sal_uInt16>(255.0 * rColor.getBlue()) * nOpacity)) >> 8));

        if(255 != rDest.getAlpha())
        {
            // both are transparent, mix new opacity by using
            // opacity = newopacity * (1 - oldopacity) + oldopacity
            rDest.setAlpha(static_cast<sal_uInt8>((nOpacity * (255 - rDest.getAlpha())) >> 8) + rDest.getAlpha());
        }
    }
    else
    {
        // dest is unused, set color
        rDest = basegfx::BPixel(rColor, static_cast<sal_uInt8>(nOpacity));
    }
}
}

class ZBufferRasterConverter3D : public basegfx::RasterConverter3D
{
private:
    const drawinglayer::processor3d::DefaultProcessor3D&    mrProcessor;
    basegfx::BZPixelRaster&                                 mrBuffer;

    // interpolators for a single line span
    basegfx::ip_single                                      maIntZ;
    basegfx::ip_triple                                      maIntColor;
    basegfx::ip_triple                                      maIntNormal;
    basegfx::ip_double                                      maIntTexture;
    basegfx::ip_triple                                      maIntInvTexture;

    // current material to use for rasterconversion
    const drawinglayer::attribute::MaterialAttribute3D*     mpCurrentMaterial;

    // some boolean flags for line span interpolator usages
    bool                                                    mbModifyColor : 1;
    bool                                                    mbUseTex : 1;
    bool                                                    mbHasTexCoor : 1;
    bool                                                    mbHasInvTexCoor : 1;
    bool                                                    mbUseNrm : 1;
    bool                                                    mbUseCol : 1;

    void getTextureCoor(basegfx::B2DPoint& rTarget) const
    {
        if(mbHasTexCoor)
        {
            rTarget.setX(maIntTexture.getX().getVal());
            rTarget.setY(maIntTexture.getY().getVal());
        }
        else if(mbHasInvTexCoor)
        {
            const double fZFactor(maIntInvTexture.getZ().getVal());
            const double fInvZFactor(basegfx::fTools::equalZero(fZFactor) ? 1.0 : 1.0 / fZFactor);
            rTarget.setX(maIntInvTexture.getX().getVal() * fInvZFactor);
            rTarget.setY(maIntInvTexture.getY().getVal() * fInvZFactor);
        }
    }

    void incrementLineSpanInterpolators(double fStep)
    {
        maIntZ.increment(fStep);

        if(mbUseTex)
        {
            if(mbHasTexCoor)
            {
                maIntTexture.increment(fStep);
            }
            else if(mbHasInvTexCoor)
            {
                maIntInvTexture.increment(fStep);
            }
        }

        if(mbUseNrm)
        {
            maIntNormal.increment(fStep);
        }

        if(mbUseCol)
        {
            maIntColor.increment(fStep);
        }
    }

    double decideColorAndOpacity(basegfx::BColor& rColor) const
    {
        // init values with full opacity and material color
        assert(nullptr != mpCurrentMaterial && "CurrentMaterial not set (!)");
        double fOpacity(1.0);
        rColor = mpCurrentMaterial->getColor();

        if(mbUseTex)
        {
            basegfx::B2DPoint aTexCoor(0.0, 0.0);
            getTextureCoor(aTexCoor);

            if(mrProcessor.getGeoTexSvx())
            {
                // calc color in spot. This may also set to invisible already when
                // e.g. bitmap textures have transparent parts
                mrProcessor.getGeoTexSvx()->modifyBColor(aTexCoor, rColor, fOpacity);
            }

            if (fOpacity > 0.0 && !basegfx::fTools::equalZero(fOpacity) && mrProcessor.getTransparenceGeoTexSvx())
            {
                // calc opacity. Object has a 2nd texture, a transparence texture
                mrProcessor.getTransparenceGeoTexSvx()->modifyOpacity(aTexCoor, fOpacity);
            }
        }

        if (fOpacity > 0.0 && !basegfx::fTools::equalZero(fOpacity))
        {
            if(mrProcessor.getGeoTexSvx())
            {
                if(mbUseNrm)
                {
                    // blend texture with phong
                    rColor = mrProcessor.getSdrLightingAttribute().solveColorModel(
                        basegfx::B3DVector(maIntNormal.getX().getVal(), maIntNormal.getY().getVal(), maIntNormal.getZ().getVal()),
                        rColor,
                        mpCurrentMaterial->getSpecular(),
                        mpCurrentMaterial->getEmission(),
                        mpCurrentMaterial->getSpecularIntensity());
                }
                else if(mbUseCol)
                {
                    // blend texture with gouraud
                    basegfx::BColor aBlendColor(maIntColor.getX().getVal(), maIntColor.getY().getVal(), maIntColor.getZ().getVal());
                    rColor *= aBlendColor;
                }
                else if(mrProcessor.getModulate())
                {
                    // blend texture with single material color
                    rColor *= mpCurrentMaterial->getColor();
                }
            }
            else
            {
                if(mbUseNrm)
                {
                    // modify color with phong
                    rColor = mrProcessor.getSdrLightingAttribute().solveColorModel(
                        basegfx::B3DVector(maIntNormal.getX().getVal(), maIntNormal.getY().getVal(), maIntNormal.getZ().getVal()),
                        rColor,
                        mpCurrentMaterial->getSpecular(),
                        mpCurrentMaterial->getEmission(),
                        mpCurrentMaterial->getSpecularIntensity());
                }
                else if(mbUseCol)
                {
                    // modify color with gouraud
                    rColor.setRed(maIntColor.getX().getVal());
                    rColor.setGreen(maIntColor.getY().getVal());
                    rColor.setBlue(maIntColor.getZ().getVal());
                }
            }

            if(mbModifyColor)
            {
                rColor = mrProcessor.getBColorModifierStack().getModifiedColor(rColor);
            }
        }

        return fOpacity;
    }

    void setupLineSpanInterpolators(const basegfx::RasterConversionLineEntry3D& rA, const basegfx::RasterConversionLineEntry3D& rB)
    {
        // get inverse XDelta
        const double xInvDelta(1.0 / (rB.getX().getVal() - rA.getX().getVal()));

        // prepare Z-interpolator
        const double fZA(rA.getZ().getVal());
        const double fZB(rB.getZ().getVal());
        maIntZ = basegfx::ip_single(fZA, (fZB - fZA) * xInvDelta);

        // get bools and init other interpolators on demand accordingly
        mbModifyColor = mrProcessor.getBColorModifierStack().count();
        mbHasTexCoor = SCANLINE_EMPTY_INDEX != rA.getTextureIndex() && SCANLINE_EMPTY_INDEX != rB.getTextureIndex();
        mbHasInvTexCoor = SCANLINE_EMPTY_INDEX != rA.getInverseTextureIndex() && SCANLINE_EMPTY_INDEX != rB.getInverseTextureIndex();
        const bool bTextureActive(mrProcessor.getGeoTexSvx() || mrProcessor.getTransparenceGeoTexSvx());
        mbUseTex = bTextureActive && (mbHasTexCoor || mbHasInvTexCoor || mrProcessor.getSimpleTextureActive());
        const bool bUseColorTex(mbUseTex && mrProcessor.getGeoTexSvx());
        const bool bNeedNrmOrCol(!bUseColorTex || mrProcessor.getModulate());
        mbUseNrm = bNeedNrmOrCol && SCANLINE_EMPTY_INDEX != rA.getNormalIndex() && SCANLINE_EMPTY_INDEX != rB.getNormalIndex();
        mbUseCol = !mbUseNrm && bNeedNrmOrCol && SCANLINE_EMPTY_INDEX != rA.getColorIndex() && SCANLINE_EMPTY_INDEX != rB.getColorIndex();

        if(mbUseTex)
        {
            if(mbHasTexCoor)
            {
                const basegfx::ip_double& rTA(getTextureInterpolators()[rA.getTextureIndex()]);
                const basegfx::ip_double& rTB(getTextureInterpolators()[rB.getTextureIndex()]);
                maIntTexture = basegfx::ip_double(
                    rTA.getX().getVal(), (rTB.getX().getVal() - rTA.getX().getVal()) * xInvDelta,
                    rTA.getY().getVal(), (rTB.getY().getVal() - rTA.getY().getVal()) * xInvDelta);
            }
            else if(mbHasInvTexCoor)
            {
                const basegfx::ip_triple& rITA(getInverseTextureInterpolators()[rA.getInverseTextureIndex()]);
                const basegfx::ip_triple& rITB(getInverseTextureInterpolators()[rB.getInverseTextureIndex()]);
                maIntInvTexture = basegfx::ip_triple(
                    rITA.getX().getVal(), (rITB.getX().getVal() - rITA.getX().getVal()) * xInvDelta,
                    rITA.getY().getVal(), (rITB.getY().getVal() - rITA.getY().getVal()) * xInvDelta,
                    rITA.getZ().getVal(), (rITB.getZ().getVal() - rITA.getZ().getVal()) * xInvDelta);
            }
        }

        if(mbUseNrm)
        {
            const basegfx::ip_triple& rNA(getNormalInterpolators()[rA.getNormalIndex()]);
            const basegfx::ip_triple& rNB(getNormalInterpolators()[rB.getNormalIndex()]);
            maIntNormal = basegfx::ip_triple(
                rNA.getX().getVal(), (rNB.getX().getVal() - rNA.getX().getVal()) * xInvDelta,
                rNA.getY().getVal(), (rNB.getY().getVal() - rNA.getY().getVal()) * xInvDelta,
                rNA.getZ().getVal(), (rNB.getZ().getVal() - rNA.getZ().getVal()) * xInvDelta);
        }

        if(mbUseCol)
        {
            const basegfx::ip_triple& rCA(getColorInterpolators()[rA.getColorIndex()]);
            const basegfx::ip_triple& rCB(getColorInterpolators()[rB.getColorIndex()]);
            maIntColor = basegfx::ip_triple(
                rCA.getX().getVal(), (rCB.getX().getVal() - rCA.getX().getVal()) * xInvDelta,
                rCA.getY().getVal(), (rCB.getY().getVal() - rCA.getY().getVal()) * xInvDelta,
                rCA.getZ().getVal(), (rCB.getZ().getVal() - rCA.getZ().getVal()) * xInvDelta);
        }
    }

    virtual void processLineSpan(const basegfx::RasterConversionLineEntry3D& rA, const basegfx::RasterConversionLineEntry3D& rB, sal_Int32 nLine, sal_uInt32 nSpanCount) override;

public:
    ZBufferRasterConverter3D(basegfx::BZPixelRaster& rBuffer, const drawinglayer::processor3d::ZBufferProcessor3D& rProcessor)
    :   mrProcessor(rProcessor),
        mrBuffer(rBuffer),
        mpCurrentMaterial(nullptr),
        mbModifyColor(false),
        mbUseTex(false),
        mbHasTexCoor(false),
        mbHasInvTexCoor(false),
        mbUseNrm(false),
        mbUseCol(false)
    {}

    void setCurrentMaterial(const drawinglayer::attribute::MaterialAttribute3D& rMaterial)
    {
        mpCurrentMaterial = &rMaterial;
    }
};

void ZBufferRasterConverter3D::processLineSpan(const basegfx::RasterConversionLineEntry3D& rA, const basegfx::RasterConversionLineEntry3D& rB, sal_Int32 nLine, sal_uInt32 nSpanCount)
{
    if(nSpanCount & 0x0001)
        return;

    if(nLine < 0 || o3tl::make_unsigned(nLine) >= mrBuffer.getHeight())
        return;

    sal_uInt32 nXA(std::min(mrBuffer.getWidth(), static_cast<sal_uInt32>(std::max(sal_Int32(0), basegfx::fround(rA.getX().getVal())))));
    const sal_uInt32 nXB(std::min(mrBuffer.getWidth(), static_cast<sal_uInt32>(std::max(sal_Int32(0), basegfx::fround(rB.getX().getVal())))));

    if(nXA >= nXB)
        return;

    // prepare the span interpolators
    setupLineSpanInterpolators(rA, rB);

    // bring span interpolators to start condition by incrementing with the possible difference of
    // clamped and non-clamped XStart. Interpolators are setup relying on double precision
    // X-values, so that difference is the correct value to compensate for possible clampings
    incrementLineSpanInterpolators(static_cast<double>(nXA) - rA.getX().getVal());

    // prepare scanline index
    sal_uInt32 nScanlineIndex(mrBuffer.getIndexFromXY(nXA, static_cast<sal_uInt32>(nLine)));
    basegfx::BColor aNewColor;

    while(nXA < nXB)
    {
        // early-test Z values if we need to do anything at all
        const double fNewZ(std::clamp(maIntZ.getVal(), 0.0, 65535.0));
        const sal_uInt16 nNewZ(static_cast< sal_uInt16 >(fNewZ));
        sal_uInt16& rOldZ(mrBuffer.getZ(nScanlineIndex));

        if(nNewZ > rOldZ)
        {
            // detect color and opacity for this pixel
            const sal_uInt16 nOpacity(std::max(sal_Int16(0), static_cast< sal_Int16 >(decideColorAndOpacity(aNewColor) * 255.0)));

            if(nOpacity > 0)
            {
                // avoid color overrun
                aNewColor.clamp();

                if(nOpacity >= 0x00ff)
                {
                    // full opacity (not transparent), set z and color
                    rOldZ = nNewZ;
                    mrBuffer.getBPixel(nScanlineIndex) = basegfx::BPixel(aNewColor, 0xff);
                }
                else
                {
                    blendPixel(mrBuffer.getBPixel(nScanlineIndex), aNewColor, nOpacity);
                }
            }
        }

        // increments
        nScanlineIndex++;
        nXA++;
        incrementLineSpanInterpolators(1.0);
    }
}

// a tube prepared to be drawn round: its pieces, how object coordinates map to view and eye
// coordinates, and its look
struct RoundTube3D
{
    // a piece of a tube in object coordinates: its axis from start to end, whether each end is cut
    // flat or is round, and the box round it in view coordinates
    struct Piece
    {
        double mfStart[3];
        double mfEnd[3];
        double mfAxis[3];
        double mfAxisUnit[3];
        double mfAxisAxis;
        bool mbStartFlat;
        bool mbEndFlat;
        std::array<basegfx::B3DPoint, 8> maBox;
        // the depth of the box corner nearest to the eye; nothing of the tube comes nearer
        sal_uInt16 mnNearestZ;
        // the depth of the middle of the box
        double mfCenterZ;
    };

    std::vector<Piece> maPieces;
    double mfRadius;
    double mfViewToObject[4][4];
    double mfObjectToView[4][4];
    basegfx::B3DHomMatrix maObjectToEye;
    basegfx::BColor maColor;
    // 1 for an opaque tube, less for a transparent one
    double mfOpacity;
    basegfx::BColorModifierStack maColorModifiers;
};

namespace
{
double dot(const double* pA, const double* pB)
{
    return pA[0] * pB[0] + pA[1] * pB[1] + pA[2] * pB[2];
}

// where the ray from pOrigin along the unit pDirection first meets the sphere round pCentre, -1
// where it misses
double meetSphere(const double* pOrigin, const double* pDirection, const double* pCentre,
                  double fRadiusRadius)
{
    const double fFromCentre[3]
        = { pOrigin[0] - pCentre[0], pOrigin[1] - pCentre[1], pOrigin[2] - pCentre[2] };
    const double fB(dot(pDirection, fFromCentre));
    const double fH(fB * fB - dot(fFromCentre, fFromCentre) + fRadiusRadius);
    return fH >= 0.0 ? -fB - std::sqrt(fH) : -1.0;
}

// where the ray first meets the disc round pCentre whose plane stands at right angles to the unit
// pAxis, -1 where it misses
double meetDisc(const double* pOrigin, const double* pDirection, const double* pCentre,
                const double* pAxis, double fRadiusRadius)
{
    const double fTowards(dot(pDirection, pAxis));
    if (std::abs(fTowards) < 1e-9)
        return -1.0;
    const double fToCentre[3]
        = { pCentre[0] - pOrigin[0], pCentre[1] - pOrigin[1], pCentre[2] - pOrigin[2] };
    const double fT(dot(fToCentre, pAxis) / fTowards);
    const double fAway[3] = { fT * pDirection[0] - fToCentre[0], fT * pDirection[1] - fToCentre[1],
                              fT * pDirection[2] - fToCentre[2] };
    return fT >= 0.0 && dot(fAway, fAway) <= fRadiusRadius ? fT : -1.0;
}

double meetStart(const double* pOrigin, const double* pDirection, const RoundTube3D::Piece& rPiece,
                 double fRadiusRadius)
{
    return rPiece.mbStartFlat
               ? meetDisc(pOrigin, pDirection, rPiece.mfStart, rPiece.mfAxisUnit, fRadiusRadius)
               : meetSphere(pOrigin, pDirection, rPiece.mfStart, fRadiusRadius);
}

double meetEnd(const double* pOrigin, const double* pDirection, const RoundTube3D::Piece& rPiece,
               double fRadiusRadius)
{
    return rPiece.mbEndFlat
               ? meetDisc(pOrigin, pDirection, rPiece.mfEnd, rPiece.mfAxisUnit, fRadiusRadius)
               : meetSphere(pOrigin, pDirection, rPiece.mfEnd, fRadiusRadius);
}

// where the ray first meets the tube of the piece, -1 where it misses: its side, and each end as
// half a sphere where it is round or as a disc where it is cut flat. rOnAnEnd tells -1 for the
// disc at the start, 1 for the one at the end and 0 for the side and the spheres.
// Both ends lie inside the endless cylinder round the axis, so a ray missing that misses all;
// one entering it before the start or after the end can only meet that end
double meetTube(const double* pOrigin, const double* pDirection, const RoundTube3D::Piece& rPiece,
                double fRadiusRadius, int& rOnAnEnd)
{
    const double fFromStart[3] = { pOrigin[0] - rPiece.mfStart[0], pOrigin[1] - rPiece.mfStart[1],
                                   pOrigin[2] - rPiece.mfStart[2] };
    const double fAxisAxis(rPiece.mfAxisAxis);
    const double fAxisDirection(dot(rPiece.mfAxis, pDirection));
    const double fAxisFrom(dot(rPiece.mfAxis, fFromStart));
    const double fA(fAxisAxis - fAxisDirection * fAxisDirection);
    double fT(-1.0);
    rOnAnEnd = 0;

    if (fA > 1e-9 * fAxisAxis)
    {
        const double fB(fAxisAxis * dot(pDirection, fFromStart) - fAxisFrom * fAxisDirection);
        const double fC(fAxisAxis * dot(fFromStart, fFromStart) - fAxisFrom * fAxisFrom
                        - fRadiusRadius * fAxisAxis);
        const double fH(fB * fB - fA * fC);

        if (fH < 0.0)
            return -1.0;

        const double fSide((-fB - std::sqrt(fH)) / fA);
        const double fAlong(fAxisFrom + fSide * fAxisDirection);

        if (fAlong > 0.0 && fAlong < fAxisAxis)
            return fSide;

        if (fAlong <= 0.0)
        {
            fT = meetStart(pOrigin, pDirection, rPiece, fRadiusRadius);
            if (fT >= 0.0 && rPiece.mbStartFlat)
                rOnAnEnd = -1;
        }
        else
        {
            fT = meetEnd(pOrigin, pDirection, rPiece, fRadiusRadius);
            if (fT >= 0.0 && rPiece.mbEndFlat)
                rOnAnEnd = 1;
        }

        return fT;
    }

    // the ray runs along the axis and meets the nearer end first
    const double fAtStart(meetStart(pOrigin, pDirection, rPiece, fRadiusRadius));
    const double fAtEnd(meetEnd(pOrigin, pDirection, rPiece, fRadiusRadius));

    if (fAtStart >= 0.0 && (fAtEnd < 0.0 || fAtStart <= fAtEnd))
    {
        rOnAnEnd = rPiece.mbStartFlat ? -1 : 0;
        return fAtStart;
    }

    if (fAtEnd >= 0.0)
        rOnAnEnd = rPiece.mbEndFlat ? 1 : 0;

    return fAtEnd;
}
}

// helper class to buffer output for transparent rasterprimitives (filled areas
// and lines) until the end of processing. To ensure correct transparent
// visualisation, ZBuffers require to not set Z and to mix with the transparent
// color. If transparent rasterprimitives overlap, it gets necessary to
// paint transparent rasterprimitives from back to front to ensure that the
// mixing happens from back to front. For that purpose, transparent
// rasterprimitives are held in this class during the processing run, remember
// all data and will be rendered

class RasterPrimitive3D
{
private:
    std::shared_ptr< drawinglayer::texture::GeoTexSvx >     mpGeoTexSvx;
    std::shared_ptr< drawinglayer::texture::GeoTexSvx >     mpTransparenceGeoTexSvx;
    drawinglayer::attribute::MaterialAttribute3D              maMaterial;
    basegfx::B3DPolyPolygon                                   maPolyPolygon;
    std::shared_ptr< const RoundTube3D >                      mpRoundTube;
    size_t                                                    mnRoundTubePiece = 0;
    double                                                    mfCenterZ;

    bool                                                      mbModulate : 1;
    bool                                                      mbFilter : 1;
    bool                                                      mbSimpleTextureActive : 1;
    bool                                                      mbIsLine : 1;

public:
    RasterPrimitive3D(
        std::shared_ptr< drawinglayer::texture::GeoTexSvx > pGeoTexSvx,
        std::shared_ptr< drawinglayer::texture::GeoTexSvx > pTransparenceGeoTexSvx,
        const drawinglayer::attribute::MaterialAttribute3D& rMaterial,
        const basegfx::B3DPolyPolygon& rPolyPolygon,
        bool bModulate,
        bool bFilter,
        bool bSimpleTextureActive,
        bool bIsLine)
    :   mpGeoTexSvx(std::move(pGeoTexSvx)),
        mpTransparenceGeoTexSvx(std::move(pTransparenceGeoTexSvx)),
        maMaterial(rMaterial),
        maPolyPolygon(rPolyPolygon),
        mfCenterZ(basegfx::utils::getRange(rPolyPolygon).getCenter().getZ()),
        mbModulate(bModulate),
        mbFilter(bFilter),
        mbSimpleTextureActive(bSimpleTextureActive),
        mbIsLine(bIsLine)
    {
    }

    RasterPrimitive3D(std::shared_ptr< const RoundTube3D > pRoundTube, size_t nPiece)
    :   mnRoundTubePiece(nPiece),
        mfCenterZ(pRoundTube->maPieces[nPiece].mfCenterZ),
        mbModulate(false),
        mbFilter(false),
        mbSimpleTextureActive(false),
        mbIsLine(false)
    {
        mpRoundTube = std::move(pRoundTube);
    }

    bool operator<(const RasterPrimitive3D& rComp) const
    {
        return mfCenterZ < rComp.mfCenterZ;
    }

    const std::shared_ptr< drawinglayer::texture::GeoTexSvx >& getGeoTexSvx() const { return mpGeoTexSvx; }
    const std::shared_ptr< drawinglayer::texture::GeoTexSvx >& getTransparenceGeoTexSvx() const { return mpTransparenceGeoTexSvx; }
    const drawinglayer::attribute::MaterialAttribute3D& getMaterial() const { return maMaterial; }
    const basegfx::B3DPolyPolygon& getPolyPolygon() const { return maPolyPolygon; }
    bool getModulate() const { return mbModulate; }
    bool getFilter() const { return mbFilter; }
    bool getSimpleTextureActive() const { return mbSimpleTextureActive; }
    bool getIsLine() const { return mbIsLine; }
    const std::shared_ptr< const RoundTube3D >& getRoundTube() const { return mpRoundTube; }
    size_t getRoundTubePiece() const { return mnRoundTubePiece; }
};


namespace drawinglayer::processor3d
{
        void ZBufferProcessor3D::rasterconvertB3DPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolygon& rHairline) const
        {
            if(getTransparenceCounter())
            {
                // transparent output; record for later sorting and painting from
                // back to front

                maRasterPrimitive3Ds.push_back(RasterPrimitive3D(
                    getGeoTexSvx(),
                    getTransparenceGeoTexSvx(),
                    rMaterial,
                    basegfx::B3DPolyPolygon(rHairline),
                    getModulate(),
                    getFilter(),
                    getSimpleTextureActive(),
                    true));
            }
            else
            {
                // do rasterconversion
                mpZBufferRasterConverter3D->setCurrentMaterial(rMaterial);

                if(mnAntiAlialize > 1)
                {
                    const bool bForceLineSnap(SvtOptionsDrawinglayer::IsAntiAliasing() && SvtOptionsDrawinglayer::IsSnapHorVerLinesToDiscrete());

                    if(bForceLineSnap)
                    {
                        basegfx::B3DHomMatrix aTransform;
                        basegfx::B3DPolygon aSnappedHairline(rHairline);
                        const double fScaleDown(1.0 / mnAntiAlialize);
                        const double fScaleUp(mnAntiAlialize);

                        // take oversampling out
                        aTransform.scale(fScaleDown, fScaleDown, 1.0);
                        aSnappedHairline.transform(aTransform);

                        // snap to integer
                        aSnappedHairline = basegfx::utils::snapPointsOfHorizontalOrVerticalEdges(aSnappedHairline);

                        // add oversampling again
                        aTransform.identity();
                        aTransform.scale(fScaleUp, fScaleUp, 1.0);

                        aSnappedHairline.transform(aTransform);

                        mpZBufferRasterConverter3D->rasterconvertB3DPolygon(aSnappedHairline, mnStartLine, mnStopLine, mnAntiAlialize);
                    }
                    else
                    {
                        mpZBufferRasterConverter3D->rasterconvertB3DPolygon(rHairline, mnStartLine, mnStopLine, mnAntiAlialize);
                    }
                }
                else
                {
                    mpZBufferRasterConverter3D->rasterconvertB3DPolygon(rHairline, mnStartLine, mnStopLine, 1);
                }
            }
        }

        void ZBufferProcessor3D::rasterconvertB3DPolyPolygon(const attribute::MaterialAttribute3D& rMaterial, const basegfx::B3DPolyPolygon& rFill) const
        {
            if(getTransparenceCounter())
            {
                // transparent output; record for later sorting and painting from
                // back to front
                maRasterPrimitive3Ds.push_back(RasterPrimitive3D(
                    getGeoTexSvx(),
                    getTransparenceGeoTexSvx(),
                    rMaterial,
                    rFill,
                    getModulate(),
                    getFilter(),
                    getSimpleTextureActive(),
                    false));
            }
            else
            {
                mpZBufferRasterConverter3D->setCurrentMaterial(rMaterial);
                mpZBufferRasterConverter3D->rasterconvertB3DPolyPolygon(rFill, &maInvEyeToView, mnStartLine, mnStopLine);
            }
        }

        std::shared_ptr<RoundTube3D> ZBufferProcessor3D::prepareRoundTube(const primitive3d::PolygonTubePrimitive3D& rTube, double fOpacity) const
        {
            const basegfx::B3DPolygon& rPolygon(rTube.getB3DPolygon());
            const sal_uInt32 nPointCount(rPolygon.count());
            const double fRadius(rTube.getRadius());

            if (nPointCount < 2 || fRadius <= 0.0)
                return nullptr;

            auto pRoundTube(std::make_shared<RoundTube3D>());
            const geometry::ViewInformation3D& rViewInformation(getViewInformation3D());
            const basegfx::B3DHomMatrix& rObjectToView(rViewInformation.getObjectToView());
            basegfx::B3DHomMatrix aViewToObject(rObjectToView);
            aViewToObject.invert();

            for (sal_uInt16 nRow(0); nRow < 4; nRow++)
            {
                for (sal_uInt16 nColumn(0); nColumn < 4; nColumn++)
                {
                    pRoundTube->mfViewToObject[nRow][nColumn] = aViewToObject.get(nRow, nColumn);
                    pRoundTube->mfObjectToView[nRow][nColumn] = rObjectToView.get(nRow, nColumn);
                }
            }

            pRoundTube->mfRadius = fRadius;
            pRoundTube->maObjectToEye = rViewInformation.getOrientation() * rViewInformation.getObjectTransformation();
            pRoundTube->maColor = rTube.getBColor();
            pRoundTube->mfOpacity = fOpacity;
            pRoundTube->maColorModifiers = maBColorModifierStack;

            // as the decomposition closes a tube: the open ends of a line by its cap, a square
            // one reaching the radius further, the ends where two pieces meet flat without a
            // join and round with one; we take round also for miter and bevel
            const bool bClosed(rPolygon.isClosed());
            const bool bCapFlat(css::drawing::LineCap_ROUND != rTube.getLineCap());
            const bool bCapSquare(css::drawing::LineCap_SQUARE == rTube.getLineCap());
            const bool bJoinFlat(basegfx::B2DLineJoin::NONE == rTube.getLineJoin());
            const sal_uInt32 nPieceCount(bClosed ? nPointCount : nPointCount - 1);
            const double* pViewW(pRoundTube->mfObjectToView[3]);

            for (sal_uInt32 a(0); a < nPieceCount; a++)
            {
                basegfx::B3DPoint aStart(rPolygon.getB3DPoint(a));
                basegfx::B3DPoint aEnd(rPolygon.getB3DPoint((a + 1) % nPointCount));
                const basegfx::B3DVector aAxis(aEnd - aStart);
                const double fLength(aAxis.getLength());

                if (basegfx::fTools::equalZero(fLength))
                    continue;

                const bool bFirst(!bClosed && 0 == a);
                const bool bFinal(!bClosed && a + 1 == nPieceCount);
                const basegfx::B3DVector aAlong(aAxis * (1.0 / fLength));

                if (bFirst && bCapSquare)
                    aStart -= aAlong * fRadius;
                if (bFinal && bCapSquare)
                    aEnd += aAlong * fRadius;

                RoundTube3D::Piece aPiece;
                const basegfx::B3DVector aLongAxis(aEnd - aStart);
                aPiece.mfStart[0] = aStart.getX();
                aPiece.mfStart[1] = aStart.getY();
                aPiece.mfStart[2] = aStart.getZ();
                aPiece.mfEnd[0] = aEnd.getX();
                aPiece.mfEnd[1] = aEnd.getY();
                aPiece.mfEnd[2] = aEnd.getZ();
                aPiece.mfAxis[0] = aLongAxis.getX();
                aPiece.mfAxis[1] = aLongAxis.getY();
                aPiece.mfAxis[2] = aLongAxis.getZ();
                aPiece.mfAxisUnit[0] = aAlong.getX();
                aPiece.mfAxisUnit[1] = aAlong.getY();
                aPiece.mfAxisUnit[2] = aAlong.getZ();
                aPiece.mfAxisAxis = aLongAxis.scalar(aLongAxis);
                aPiece.mbStartFlat = bFirst ? bCapFlat : bJoinFlat;
                aPiece.mbEndFlat = bFinal ? bCapFlat : bJoinFlat;

                // three directions at right angles, the first along the piece; the box reaches a
                // bit beyond the tube
                const basegfx::B3DVector aHelper(std::abs(aAlong.getX()) < 0.9
                                                     ? basegfx::B3DVector(1.0, 0.0, 0.0)
                                                     : basegfx::B3DVector(0.0, 1.0, 0.0));
                const basegfx::B3DVector aAcross(basegfx::cross(aAlong, aHelper).normalize());
                const basegfx::B3DVector aUp(basegfx::cross(aAlong, aAcross));
                const double fReach(fRadius * 1.01);
                double fNearestZ(0.0);
                basegfx::B3DRange aBoxRange;

                for (sal_uInt16 nCorner(0); nCorner < 8; nCorner++)
                {
                    const double fAlongSign(nCorner & 1 ? 1.0 : -1.0);
                    const double fAcrossSign(nCorner & 2 ? 1.0 : -1.0);
                    const double fUpSign(nCorner & 4 ? 1.0 : -1.0);
                    const basegfx::B3DPoint aCorner(
                        (nCorner & 1 ? aEnd : aStart)
                        + (aAlong * fAlongSign + aAcross * fAcrossSign + aUp * fUpSign) * fReach);
                    const double fCorner[3] = { aCorner.getX(), aCorner.getY(), aCorner.getZ() };

                    // a corner behind the eye has no place on the screen, we leave such a tube to
                    // its polygons
                    if (dot(pViewW, fCorner) + pViewW[3] <= 0.0)
                        return nullptr;

                    aPiece.maBox[nCorner] = rObjectToView * aCorner;
                    aBoxRange.expand(aPiece.maBox[nCorner]);
                    fNearestZ = std::max(fNearestZ, aPiece.maBox[nCorner].getZ());
                }

                aPiece.mnNearestZ = static_cast<sal_uInt16>(std::min(65535.0, std::ceil(fNearestZ)));
                aPiece.mfCenterZ = aBoxRange.getCenter().getZ();
                pRoundTube->maPieces.push_back(aPiece);
            }

            if (pRoundTube->maPieces.empty())
                return nullptr;

            return pRoundTube;
        }

        template <class Target>
        void ZBufferProcessor3D::drawRoundTubeTo(const RoundTube3D& rTube, size_t nFirstPiece, size_t nEndPiece, Target& rTarget) const
        {
            const attribute::MaterialAttribute3D aMaterial(rTube.maColor);
            const double fRadiusRadius(rTube.mfRadius * rTube.mfRadius);
            const sal_Int32 nWidth(mrBZPixelRaster.getWidth());
            const sal_Int32 nFirstRow(std::max(sal_Int32(0), sal_Int32(mnStartLine)));
            const sal_Int32 nStopRow(std::min(sal_Int32(mrBZPixelRaster.getHeight()), sal_Int32(mnStopLine)));
            const double (&rViewToObject)[4][4](rTube.mfViewToObject);
            const double (&rObjectToView)[4][4](rTube.mfObjectToView);

            // the rays start in front of every box, also where a fat tube reaches out of the
            // depth range of the scene
            double fRayStartZ(65535.5);

            for (size_t nPiece(nFirstPiece); nPiece < nEndPiece; nPiece++)
                for (const basegfx::B3DPoint& rCorner : rTube.maPieces[nPiece].maBox)
                    fRayStartZ = std::max(fRayStartZ, rCorner.getZ() + 1.0);

            for (size_t nPiece(nFirstPiece); nPiece < nEndPiece; nPiece++)
            {
                const RoundTube3D::Piece& rPiece(rTube.maPieces[nPiece]);
                const std::array<basegfx::B3DPoint, 8>& rBox(rPiece.maBox);
                double fTop(rBox[0].getY());
                double fBottom(fTop);

                for (const basegfx::B3DPoint& rCorner : rBox)
                {
                    fTop = std::min(fTop, rCorner.getY());
                    fBottom = std::max(fBottom, rCorner.getY());
                }

                const sal_Int32 nRowEnd(std::min(nStopRow, sal_Int32(std::floor(fBottom)) + 1));

                for (sal_Int32 nRow(std::max(nFirstRow, sal_Int32(std::ceil(fTop)))); nRow < nRowEnd; nRow++)
                {
                    // the row crosses the outline of the box where it crosses a line between two
                    // of its corners
                    const double fY(nRow);
                    double fLeft(std::numeric_limits<double>::max());
                    double fRight(std::numeric_limits<double>::lowest());

                    for (sal_uInt16 i(0); i < 8; i++)
                    {
                        for (sal_uInt16 j(i + 1); j < 8; j++)
                        {
                            const basegfx::B3DPoint& rA(rBox[i]);
                            const basegfx::B3DPoint& rB(rBox[j]);

                            if (fY < std::min(rA.getY(), rB.getY()) || fY > std::max(rA.getY(), rB.getY()))
                                continue;

                            const double fDeltaY(rB.getY() - rA.getY());

                            if (basegfx::fTools::equalZero(fDeltaY))
                            {
                                fLeft = std::min(fLeft, std::min(rA.getX(), rB.getX()));
                                fRight = std::max(fRight, std::max(rA.getX(), rB.getX()));
                            }
                            else
                            {
                                const double fX(rA.getX() + (fY - rA.getY()) / fDeltaY * (rB.getX() - rA.getX()));
                                fLeft = std::min(fLeft, fX);
                                fRight = std::max(fRight, fX);
                            }
                        }
                    }

                    if (fLeft > fRight)
                        continue;

                    const sal_Int32 nColumnEnd(std::min(nWidth, sal_Int32(std::floor(fRight)) + 1));
                    sal_Int32 nColumn(std::max(sal_Int32(0), sal_Int32(std::ceil(fLeft))));

                    // the ray of a pixel goes from in front of the scene to behind it; in
                    // homogeneous coordinates both of its points grow by the same step per column
                    double fRowNear[4];
                    double fRowFar[4];

                    for (sal_uInt16 nLine(0); nLine < 4; nLine++)
                    {
                        const double* pLine(rViewToObject[nLine]);
                        fRowFar[nLine] = pLine[1] * fY + pLine[3];
                        fRowNear[nLine] = fRowFar[nLine] + pLine[2] * fRayStartZ;
                    }

                    for (; nColumn < nColumnEnd; nColumn++)
                    {
                        const sal_uInt16 nOldZ(rTarget.getZ(nColumn, nRow));

                        if (nOldZ >= rPiece.mnNearestZ)
                            continue;

                        double fNear[4];
                        double fFar[4];

                        for (sal_uInt16 nLine(0); nLine < 4; nLine++)
                        {
                            const double fStep(rViewToObject[nLine][0] * nColumn);
                            fNear[nLine] = fRowNear[nLine] + fStep;
                            fFar[nLine] = fRowFar[nLine] + fStep;
                        }

                        const double fInverseNearW(1.0 / fNear[3]);
                        const double fInverseFarW(1.0 / fFar[3]);
                        const double fOrigin[3] = { fNear[0] * fInverseNearW, fNear[1] * fInverseNearW,
                                                    fNear[2] * fInverseNearW };
                        double fDirection[3] = { fFar[0] * fInverseFarW - fOrigin[0],
                                                 fFar[1] * fInverseFarW - fOrigin[1],
                                                 fFar[2] * fInverseFarW - fOrigin[2] };
                        const double fInverseLength(1.0 / std::sqrt(dot(fDirection, fDirection)));
                        fDirection[0] *= fInverseLength;
                        fDirection[1] *= fInverseLength;
                        fDirection[2] *= fInverseLength;

                        int nOnAnEnd(0);
                        const double fT(meetTube(fOrigin, fDirection, rPiece, fRadiusRadius, nOnAnEnd));

                        if (fT < 0.0)
                            continue;

                        const double fHit[3] = { fOrigin[0] + fT * fDirection[0], fOrigin[1] + fT * fDirection[1],
                                                 fOrigin[2] + fT * fDirection[2] };
                        const double fViewZ((dot(rObjectToView[2], fHit) + rObjectToView[2][3])
                                            / (dot(rObjectToView[3], fHit) + rObjectToView[3][3]));
                        const sal_uInt16 nZ(static_cast<sal_uInt16>(std::clamp(fViewZ, 0.0, 65535.0)));

                        if (nZ <= nOldZ)
                            continue;

                        basegfx::B3DVector aNormal;

                        if (0 != nOnAnEnd)
                        {
                            aNormal = basegfx::B3DVector(rPiece.mfAxis[0], rPiece.mfAxis[1], rPiece.mfAxis[2]) * double(nOnAnEnd);
                        }
                        else
                        {
                            const double fFromStart[3] = { fHit[0] - rPiece.mfStart[0], fHit[1] - rPiece.mfStart[1],
                                                           fHit[2] - rPiece.mfStart[2] };
                            const double fShare(std::clamp(dot(fFromStart, rPiece.mfAxis) / rPiece.mfAxisAxis, 0.0, 1.0));
                            aNormal = basegfx::B3DVector(fFromStart[0] - fShare * rPiece.mfAxis[0],
                                                         fFromStart[1] - fShare * rPiece.mfAxis[1],
                                                         fFromStart[2] - fShare * rPiece.mfAxis[2]);
                        }

                        aNormal = rTube.maObjectToEye * aNormal;
                        aNormal.normalize();

                        basegfx::BColor aColor(getSdrLightingAttribute().solveColorModel(
                            aNormal, aMaterial.getColor(), aMaterial.getSpecular(),
                            aMaterial.getEmission(), aMaterial.getSpecularIntensity()));
                        aColor = rTube.maColorModifiers.getModifiedColor(aColor);
                        aColor.clamp();
                        rTarget.set(nColumn, nRow, nZ, aColor);
                    }
                }
            }
        }

        void ZBufferProcessor3D::drawRoundTube(const RoundTube3D& rTube, size_t nFirstPiece, size_t nEndPiece) const
        {
            if (rTube.mfOpacity >= 1.0)
            {
                // an opaque tube goes straight into the raster
                struct Raster
                {
                    basegfx::BZPixelRaster& mrRaster;

                    sal_uInt16 getZ(sal_Int32 nX, sal_Int32 nY) const
                    {
                        return mrRaster.getZ(mrRaster.getIndexFromXY(nX, nY));
                    }

                    void set(sal_Int32 nX, sal_Int32 nY, sal_uInt16 nZ, const basegfx::BColor& rColor)
                    {
                        const sal_uInt32 nIndex(mrRaster.getIndexFromXY(nX, nY));
                        mrRaster.getZ(nIndex) = nZ;
                        mrRaster.getBPixel(nIndex) = basegfx::BPixel(rColor, 0xff);
                    }
                };

                Raster aRaster{ mrBZPixelRaster };
                drawRoundTubeTo(rTube, nFirstPiece, nEndPiece, aRaster);
                return;
            }

            // a transparent tube is mixed into the raster after everything opaque is in and
            // leaves the depths as they are
            struct Blend
            {
                basegfx::BZPixelRaster& mrRaster;
                sal_uInt16 mnOpacity;

                sal_uInt16 getZ(sal_Int32 nX, sal_Int32 nY) const
                {
                    return mrRaster.getZ(mrRaster.getIndexFromXY(nX, nY));
                }

                void set(sal_Int32 nX, sal_Int32 nY, sal_uInt16 /*nZ*/, const basegfx::BColor& rColor)
                {
                    blendPixel(mrRaster.getBPixel(mrRaster.getIndexFromXY(nX, nY)), rColor, mnOpacity);
                }
            };

            const sal_uInt16 nOpacity(static_cast<sal_uInt16>(std::clamp(rTube.mfOpacity * 255.0, 0.0, 254.0)));

            if (!nOpacity)
                return;

            Blend aBlend{ mrBZPixelRaster, nOpacity };
            drawRoundTubeTo(rTube, nFirstPiece, nEndPiece, aBlend);
        }

        void ZBufferProcessor3D::processBasePrimitive3D(const primitive3d::BasePrimitive3D& rBasePrimitive)
        {
            if (PRIMITIVE3D_ID_POLYGONTUBEPRIMITIVE3D != rBasePrimitive.getPrimitive3DID()
                || getGeoTexSvx())
            {
                DefaultProcessor3D::processBasePrimitive3D(rBasePrimitive);
                return;
            }

            const auto& rTube(static_cast<const primitive3d::PolygonTubePrimitive3D&>(rBasePrimitive));

            if (!getTransparenceCounter() && !getTransparenceGeoTexSvx())
            {
                processTube(rTube, 1.0);
                return;
            }

            // the transparence of a line is the same all over it, a texture of a single value
            if (!getTransparenceGeoTexSvx() || !getSimpleTextureActive())
            {
                DefaultProcessor3D::processBasePrimitive3D(rBasePrimitive);
                return;
            }

            double fOpacity(1.0);
            getTransparenceGeoTexSvx()->modifyOpacity(basegfx::B2DPoint(), fOpacity);

            if (fOpacity <= 0.0)
                return;

            processTube(rTube, std::min(fOpacity, 0.999));
        }

        void ZBufferProcessor3D::processTube(const primitive3d::PolygonTubePrimitive3D& rTube, double fOpacity)
        {
            // the walks of the same content meet the same tubes in the same order, so the count
            // names a tube in all of them
            const size_t nTube(mnTubesMet++);

            if (mpPreparingTubes)
            {
                // a slice gets every size-th tube; the polygons of a tube left to them are made
                // ready with it, so the count of the other polygons is the same in all walks
                std::vector<std::vector<PreparedTube>>& rSlices(*mpPreparingTubes);
                if (nTube % rSlices.size() != mnPreparingSlice)
                    return;
                PreparedTube aTube;
                aTube.mpRoundTube = prepareRoundTube(rTube, fOpacity);
                if (!aTube.mpRoundTube)
                {
                    mpGroupPreparing = &aTube.maFills;
                    DefaultProcessor3D::processBasePrimitive3D(rTube);
                    mpGroupPreparing = nullptr;
                }
                rSlices[mnPreparingSlice].push_back(std::move(aTube));
                return;
            }

            std::shared_ptr<RoundTube3D> pRoundTube;
            const std::vector<PreparedFill>* pFills(nullptr);

            if (mpPreparedTubes)
            {
                const std::vector<PreparedTube>& rSlice((*mpPreparedTubes)[nTube % mpPreparedTubes->size()]);
                const size_t nAt(nTube / mpPreparedTubes->size());
                if (nAt >= rSlice.size())
                    return;
                pRoundTube = rSlice[nAt].mpRoundTube;
                pFills = &rSlice[nAt].maFills;
            }
            else
                pRoundTube = prepareRoundTube(rTube, fOpacity);

            if (!pRoundTube)
            {
                mpGroupPrepared = pFills;
                mnGroupFillsMet = 0;
                DefaultProcessor3D::processBasePrimitive3D(rTube);
                mpGroupPrepared = nullptr;
                return;
            }

            if (pRoundTube->mfOpacity >= 1.0)
            {
                drawRoundTube(*pRoundTube, 0, pRoundTube->maPieces.size());
                return;
            }

            // as transparent polygons, each piece waits on its own to be drawn back to front
            for (size_t nPiece(0); nPiece < pRoundTube->maPieces.size(); nPiece++)
                maRasterPrimitive3Ds.emplace_back(pRoundTube, nPiece);
        }

        ZBufferProcessor3D::ZBufferProcessor3D(
            const geometry::ViewInformation3D& rViewInformation3D,
            const attribute::SdrSceneAttribute& rSdrSceneAttribute,
            const attribute::SdrLightingAttribute& rSdrLightingAttribute,
            const basegfx::B2DRange& rVisiblePart,
            sal_uInt16 nAntiAlialize,
            double fFullViewSizeX,
            double fFullViewSizeY,
            basegfx::BZPixelRaster& rBZPixelRaster,
            sal_uInt32 nStartLine,
            sal_uInt32 nStopLine)
        :   DefaultProcessor3D(rViewInformation3D, rSdrSceneAttribute, rSdrLightingAttribute),
            mrBZPixelRaster(rBZPixelRaster),
            mnAntiAlialize(nAntiAlialize),
            mnStartLine(nStartLine),
            mnStopLine(nStopLine)
        {
            // create DeviceToView for Z-Buffer renderer since Z is handled
            // different from standard 3D transformations (Z is mirrored). Also
            // the transformation includes the step from unit device coordinates
            // to discrete units ([-1.0 .. 1.0] -> [minDiscrete .. maxDiscrete]
            basegfx::B3DHomMatrix aDeviceToView;

            {
                // step one:
                //
                // bring from [-1.0 .. 1.0] in X,Y and Z to [0.0 .. 1.0]. Also
                // necessary to
                // - flip Y due to screen orientation
                // - flip Z due to Z-Buffer orientation from back to front

                aDeviceToView.scale(0.5, -0.5, -0.5);
                aDeviceToView.translate(0.5, 0.5, 0.5);
            }

            {
                // step two:
                //
                // bring from [0.0 .. 1.0] in X,Y and Z to view coordinates
                //
                // #i102611#
                // also: scale Z to [1.5 .. 65534.5]. Normally, a range of [0.0 .. 65535.0]
                // could be used, but a 'unused' value is needed, so '0' is used what reduces
                // the range to [1.0 .. 65535.0]. It has also shown that small numerical errors
                // (smaller as basegfx::fTools::mfSmallValue, which is 0.000000001) happen.
                // Instead of checking those by basegfx::fTools methods which would cost
                // runtime, just add another 0.5 tolerance to the start and end of the Z-Buffer
                // range, thus resulting in [1.5 .. 65534.5]
                const double fMaxZDepth(65533.0);
                aDeviceToView.translate(-rVisiblePart.getMinX(), -rVisiblePart.getMinY(), 0.0);

                if(mnAntiAlialize)
                    aDeviceToView.scale(fFullViewSizeX * mnAntiAlialize, fFullViewSizeY * mnAntiAlialize, fMaxZDepth);
                else
                    aDeviceToView.scale(fFullViewSizeX, fFullViewSizeY, fMaxZDepth);

                aDeviceToView.translate(0.0, 0.0, 1.5);
            }

            // update local ViewInformation3D with own DeviceToView
            const geometry::ViewInformation3D aNewViewInformation3D(
                getViewInformation3D().getObjectTransformation(),
                getViewInformation3D().getOrientation(),
                getViewInformation3D().getProjection(),
                aDeviceToView,
                getViewInformation3D().getViewTime(),
                getViewInformation3D().getExtendedInformationSequence());
            setViewInformation3D(aNewViewInformation3D);

            // prepare inverse EyeToView transformation. This can be done in constructor
            // since changes in object transformations when processing TransformPrimitive3Ds
            // do not influence this prepared partial transformation
            maInvEyeToView = getViewInformation3D().getDeviceToView() * getViewInformation3D().getProjection();
            maInvEyeToView.invert();

            // prepare maRasterRange
            maRasterRange.reset();
            maRasterRange.expand(basegfx::B2DPoint(0.0, nStartLine));
            maRasterRange.expand(basegfx::B2DPoint(rBZPixelRaster.getWidth(), nStopLine));

            // the raster converter rounds a hairline to the nearest lines; an oversampled one may
            // be snapped by half a pixel, and is drawn as a quad of half the width plus a quarter
            // to each side
            mfHairlineReach = mnAntiAlialize > 1
                ? mnAntiAlialize * 0.5 + (mnAntiAlialize + 0.5) * 0.5 + 0.5
                : 0.5;

            // create the raster converter
            mpZBufferRasterConverter3D.reset( new ZBufferRasterConverter3D(rBZPixelRaster, *this) );
        }

        ZBufferProcessor3D::~ZBufferProcessor3D()
        {
            mpZBufferRasterConverter3D.reset();

            if(!maRasterPrimitive3Ds.empty())
            {
                OSL_FAIL("ZBufferProcessor3D: destructed, but there are unrendered transparent geometries. Use ZBufferProcessor3D::finish() to render these (!)");
            }
        }

        void ZBufferProcessor3D::finish()
        {
            if(maRasterPrimitive3Ds.empty())
                return;

            // there are transparent rasterprimitives
            const sal_uInt32 nSize(maRasterPrimitive3Ds.size());

            if(nSize > 1)
            {
                // sort them from back to front
                std::sort(maRasterPrimitive3Ds.begin(), maRasterPrimitive3Ds.end());
            }

            for(sal_uInt32 a(0); a < nSize; a++)
            {
                // paint each one by setting the remembered data and calling
                // the render method
                const RasterPrimitive3D& rCandidate = maRasterPrimitive3Ds[a];

                if(rCandidate.getRoundTube())
                {
                    drawRoundTube(*rCandidate.getRoundTube(), rCandidate.getRoundTubePiece(), rCandidate.getRoundTubePiece() + 1);
                    continue;
                }

                mpGeoTexSvx = rCandidate.getGeoTexSvx();
                mpTransparenceGeoTexSvx = rCandidate.getTransparenceGeoTexSvx();
                mbModulate = rCandidate.getModulate();
                mbFilter = rCandidate.getFilter();
                mbSimpleTextureActive = rCandidate.getSimpleTextureActive();

                if(rCandidate.getIsLine())
                {
                    rasterconvertB3DPolygon(
                        rCandidate.getMaterial(),
                        rCandidate.getPolyPolygon().getB3DPolygon(0));
                }
                else
                {
                    rasterconvertB3DPolyPolygon(
                        rCandidate.getMaterial(),
                        rCandidate.getPolyPolygon());
                }
            }

            // delete them to signal the destructor that all is done and
            // to allow asserting there
            maRasterPrimitive3Ds.clear();
        }

} // end of namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
