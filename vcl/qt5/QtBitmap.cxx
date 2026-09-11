/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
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

#include <sal/config.h>

#include <QtBitmap.hxx>
#include <QtTools.hxx>
#include <QtGraphics.hxx>

#include <svdata.hxx>
#include <salinst.hxx>

#include <vcl/BitmapColor.hxx>

#include <QtCore/QVector>
#include <QtGui/QImage>
#include <QtGui/QColor>

QtBitmap::QtBitmap() {}

QtBitmap::QtBitmap(const QImage& rImage) { m_pImage.reset(new QImage(rImage)); }

bool QtBitmap::Create(const Size& rSize, vcl::PixelFormat ePixelFormat, const BitmapPalette& rPal)
{
    assert(!m_pImage);
    if (ePixelFormat == vcl::PixelFormat::INVALID)
        return false;

    if (ePixelFormat == vcl::PixelFormat::N8_BPP)
        assert(256 >= rPal.GetEntryCount());

    m_pImage.reset(new QImage(toQSize(rSize), getBitFormat(ePixelFormat)));
    m_pImage->fill(Qt::transparent);
    m_aPalette = rPal;

    auto count = rPal.GetEntryCount();
    if (count)
    {
        QVector<QRgb> aColorTable(count);
        for (unsigned i = 0; i < count; ++i)
            aColorTable[i] = qRgb(rPal[i].GetRed(), rPal[i].GetGreen(), rPal[i].GetBlue());
        m_pImage->setColorTable(std::move(aColorTable));
    }
    return true;
}

bool QtBitmap::Create(const SalBitmap& rSalBmp)
{
    assert(!m_pImage);
    const QtBitmap* pBitmap = static_cast<const QtBitmap*>(&rSalBmp);
    m_pImage.reset(new QImage(*pBitmap->m_pImage));
    m_aPalette = pBitmap->m_aPalette;
    return true;
}

bool QtBitmap::Create(const SalBitmap& rSalBmp, SalGraphics& rSalGraphics)
{
    assert(!m_pImage);
    const QtBitmap* pBitmap = static_cast<const QtBitmap*>(&rSalBmp);
    QImage* pImage = static_cast<QtGraphics*>(&rSalGraphics)->getQImage();
    m_pImage.reset(new QImage(pBitmap->m_pImage->convertToFormat(pImage->format())));
    m_pImage->setDevicePixelRatio(pBitmap->m_pImage->devicePixelRatio());
    return true;
}

Size QtBitmap::GetSize() const
{
    if (m_pImage)
    {
        auto scaleFactor = m_pImage->devicePixelRatio();

        const QSize aLogicalSize(qRound(m_pImage->width() / scaleFactor),
                                 qRound(m_pImage->height() / scaleFactor));
        return toSize(aLogicalSize);
    }
    return Size();
}

ScanlineFormat QtBitmap::GetScanlineFormat() const
{
    if (!m_pImage)
        return ScanlineFormat::NONE;
    auto nBits = getFormatBits(m_pImage->format());
    switch (nBits)
    {
        case 8:
            return ScanlineFormat::N8BitPal;
        case 24:
            return ScanlineFormat::N24BitTcRgb;
        case 32:
        {
#ifdef OSL_BIGENDIAN
            return ScanlineFormat::N32BitTcArgb;
#else
            return ScanlineFormat::N32BitTcBgra;
#endif
        }
        default:
            abort();
    }
}

BitmapBuffer* QtBitmap::AcquireBuffer(BitmapAccessMode mode)
{
    static const BitmapPalette aEmptyPalette;

    assert(!m_writeAccessTaken && "multiple write or read/write access is not permitted!");

    if (!m_pImage)
        return nullptr;

    if (mode == BitmapAccessMode::Write)
    {
        assert(m_bufferReaders == 0);
        m_writeAccessTaken = true;
    }
    else if (mode == BitmapAccessMode::Read)
    {
        ++m_bufferReaders;
    }

    const qreal fScale = m_pImage->devicePixelRatio();

    if (fScale != 1.0 && !m_pScaledBuffer)
    {
        assert(m_bufferReaders == 1 || m_writeAccessTaken);
        const QSize aLogicalSize(qRound(m_pImage->width() / fScale),
                                 qRound(m_pImage->height() / fScale));

        m_pScaledBuffer = std::make_unique<QImage>(
            m_pImage->scaled(aLogicalSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        m_pScaledBuffer->setDevicePixelRatio(1.0);
    }

    QImage& rImage = m_pScaledBuffer ? *m_pScaledBuffer : *m_pImage;

    BitmapBuffer* pBuffer = new BitmapBuffer;

    pBuffer->mnWidth = rImage.width();
    pBuffer->mnHeight = rImage.height();
    pBuffer->mnBitCount = getFormatBits(rImage.format());
    pBuffer->mpBits = mode == BitmapAccessMode::Info ? nullptr : rImage.bits();
    pBuffer->mnScanlineSize = rImage.bytesPerLine();
    pBuffer->meDirection = ScanlineDirection::TopDown;
    pBuffer->meFormat = GetScanlineFormat();

    switch (pBuffer->mnBitCount)
    {
        case 1:
            pBuffer->maPalette = m_aPalette;
            break;
        case 8:
            pBuffer->maPalette = m_aPalette;
            break;
        case 24:
            pBuffer->maPalette = aEmptyPalette;
            break;
        case 32:
        {
            pBuffer->maPalette = aEmptyPalette;
            break;
        }
        default:
            assert(false);
    }

    return pBuffer;
}

void QtBitmap::ReleaseBuffer(BitmapBuffer* pBuffer, BitmapAccessMode nMode)
{
    if (nMode == BitmapAccessMode::Write)
    {
        assert(m_bufferReaders == 0);
        m_aPalette = pBuffer->maPalette;

        const auto nCount = m_aPalette.GetEntryCount();
        if (pBuffer->mnBitCount != 4 && nCount)
        {
            QVector<QRgb> aColorTable(nCount);
            for (unsigned i = 0; i < nCount; ++i)
            {
                aColorTable[i] = qRgb(m_aPalette[i].GetRed(), m_aPalette[i].GetGreen(),
                                      m_aPalette[i].GetBlue());
            }
            QImage& rImage = m_pScaledBuffer ? *m_pScaledBuffer : *m_pImage;
            rImage.setColorTable(std::move(aColorTable));
        }

        if (m_pScaledBuffer)
        {
            const qreal fScale = m_pImage->devicePixelRatio();
            *m_pImage = m_pScaledBuffer->scaled(m_pImage->size(), Qt::IgnoreAspectRatio,
                                                Qt::FastTransformation);
            m_pImage->setDevicePixelRatio(fScale);
        }
        m_writeAccessTaken = false;

        InvalidateChecksum();
    }
    else if (nMode == BitmapAccessMode::Read)
    {
        --m_bufferReaders;
    }

    delete pBuffer;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
