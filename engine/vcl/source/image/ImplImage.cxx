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

#include <sal/log.hxx>
#include <comphelper/kit.hxx>

#include <vcl/svapp.hxx>
#include <vcl/bitmap/BitmapFilter.hxx>
#include <vcl/gdimtf.hxx>
#include <vcl/settings.hxx>
#include <vcl/virdev.hxx>
#include <vcl/ImageTree.hxx>
#include <vcl/skia/SkiaHelper.hxx>

#include <bitmap/BitmapDisabledImageFilter.hxx>

#include <image.h>
#include <salgdi.hxx>

#include <utility>

ImplImage::ImplImage(const Bitmap &rBitmap)
    : maBitmapChecksum(0)
    , maSizePixel(rBitmap.GetSizePixel())
    , maBitmap(rBitmap)
{
}

ImplImage::ImplImage(OUString aStockName)
    : maBitmapChecksum(0)
    , maStockName(std::move(aStockName))
{
}

ImplImage::ImplImage(const GDIMetaFile& rMetaFile)
    : maBitmapChecksum(0)
    , maSizePixel(rMetaFile.GetPrefSize())
    , mxMetaFile(new GDIMetaFile(rMetaFile))
{
}

bool ImplImage::loadStockAtScale(SalGraphics* pGraphics, Bitmap &rBitmap)
{
    Bitmap aBitmap;

    ImageLoadFlags eScalingFlags = ImageLoadFlags::NONE;
    sal_Int32 nScalePercentage = -1;

    double fScale(1.0);
    OUString aIconTheme = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
    if (pGraphics && pGraphics->ShouldDownscaleIconsAtSurface(fScale)) // scale at the surface
    {
        nScalePercentage = fScale * 100.0;
        eScalingFlags = ImageLoadFlags::IgnoreScalingFactor;
    }

    if (!ImageTree::get().loadImage(maStockName, aIconTheme, aBitmap, true,
                                    nScalePercentage, eScalingFlags))
    {
        /* If the uno command has parameters, passed in from a toolbar,
         * recover from failure by removing the parameters from the file name
         */
        if (maStockName.indexOf("%3f") > 0)
        {
            sal_Int32 nStart = maStockName.indexOf("%3f");
            sal_Int32 nEnd = maStockName.lastIndexOf(".");

            OUString aFileName = maStockName.replaceAt(nStart, nEnd - nStart, u"");
            if (!ImageTree::get().loadImage(aFileName, aIconTheme, aBitmap, true,
                                            nScalePercentage, eScalingFlags))
            {
                SAL_WARN_IF(!bOptional, "vcl",
                            "Failed to load scaled image from " << maStockName << " and "
                                                                << aFileName << " at " << fScale);
                return false;
            }
        }
        else
        {
            SAL_WARN_IF(!bOptional, "vcl",
                        "Failed to load scaled image from " << maStockName << " at " << fScale);
            return false;
        }
    }
    rBitmap = std::move(aBitmap);
    return true;
}

void ImplImage::loadStock()
{
    if (!isStock() || !maBitmap.IsEmpty())
        return;

    // An icon that draws nothing keeps the size that its file gives.
    if (loadStockAtScale(nullptr, maBitmap) && isSizeEmpty())
    {
        assert(maDisabledBitmap.IsEmpty());
        assert(maBitmapChecksum == 0);
        maSizePixel = maBitmap.GetSizePixel();
    }
}

Size ImplImage::getSizePixel()
{
    if (isSizeEmpty() && isStock())
    {
        // Layout asks for the size of many images that it never draws, so the size comes from
        // the file of the icon where it can.
        const OUString aIconTheme
            = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
        Size aSize;
        if (ImageTree::get().getImageSize(maStockName, aIconTheme, aSize, true))
            maSizePixel = aSize;
        else
            loadStock();
    }
    return maSizePixel;
}

/// non-HiDPI compatibility method.
Bitmap const & ImplImage::getBitmap(bool bDisabled)
{
    loadStock(); // at unity scale.
    if (bDisabled)
    {
        // Changed since we last generated this.
        BitmapChecksum aChecksum = maBitmap.GetChecksum();
        if (maBitmapChecksum != aChecksum ||
            maDisabledBitmap.GetSizePixel() != maBitmap.GetSizePixel())
        {
            maDisabledBitmap = maBitmap;
            BitmapFilter::Filter(maDisabledBitmap, BitmapDisabledImageFilter());
            maBitmapChecksum = aChecksum;
        }
        return maDisabledBitmap;
    }

    return maBitmap;
}

void ImplImage::SetOptional(bool bValue) { bOptional = bValue; }

bool ImplImage::isEqual(const ImplImage &ref) const
{
    if (isStock() != ref.isStock())
        return false;
    if (isStock())
        return maStockName == ref.maStockName;
    else
        return maBitmap == ref.maBitmap;
}

Bitmap const & ImplImage::getBitmapForHiDPI(bool bDisabled, SalGraphics* pGraphics)
{
    if ((isStock() || mxMetaFile) && pGraphics)
    {   // check we have the right bitmap cached.
        double fScale = 1.0;
        pGraphics->ShouldDownscaleIconsAtSurface(fScale);
        Size aTarget(maSizePixel.Width()*fScale,
                     maSizePixel.Height()*fScale);
        if (maBitmap.GetSizePixel() != aTarget)
        {
            if (isStock())
                loadStockAtScale(pGraphics, maBitmap);
            else // if (mxMetaFile)
            {
                ScopedVclPtrInstance<VirtualDevice> aVDev(DeviceFormat::WITH_ALPHA);

                // Fix white background in font color and font background color
                // in the Breeze icons by setting the alpha mask to transparent
                bool bAlphaMaskTransparent = true;
#if HAVE_FEATURE_SKIA
                if (SkiaHelper::isVCLSkiaEnabled() && SkiaHelper::isAlphaMaskBlendingEnabled())
                    bAlphaMaskTransparent = false;
#endif
                aVDev->SetOutputSizePixel(aTarget, true, bAlphaMaskTransparent);
                mxMetaFile->WindStart();
                mxMetaFile->Play(*aVDev, Point(), aTarget);
                maBitmap = aVDev->GetBitmap(Point(), aTarget);
            }
        }
    }
    return getBitmap(bDisabled);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
