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

#include <bitmap/BitmapScaleConvolutionRows.hxx>

#ifdef LO_ARM64_NEON_AVAILABLE

#include <arm_neon.h>

namespace vcl::bitmap::convolution
{
namespace
{
constexpr int32_t constRounding = 1 << (constWeightShift - 1);

uint8_t toByte(int32_t nValue)
{
    nValue >>= constWeightShift;
    return uint8_t(nValue < 0 ? 0 : (nValue > 255 ? 255 : nValue));
}

// Shifts out the weight bits of 8 sums, and narrows them to bytes. The saturation clamps to 0..255.
uint8x8_t toBytes(int32x4_t aLow, int32x4_t aHigh)
{
    const uint16x8_t aWords = vcombine_u16(vqmovun_s32(vshrq_n_s32(aLow, constWeightShift)),
                                           vqmovun_s32(vshrq_n_s32(aHigh, constWeightShift)));
    return vqmovn_u16(aWords);
}

// The bytes of 4 pixels, widened to 16 bits. The values fit in a signed 16-bit lane, so they can
// be multiplied by the signed weights.
int16x8_t lowHalf(uint8x16_t aBytes)
{
    return vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(aBytes)));
}

int16x8_t highHalf(uint8x16_t aBytes) { return vreinterpretq_s16_u16(vmovl_high_u8(aBytes)); }
}

void convolveRowN32NEON(const uint8_t* pSource, uint8_t* pDestination, int32_t nDestinationWidth,
                        const int16_t* pWeights, const int32_t* pStarts, int32_t nWindow)
{
    const int32_t nWeightCount = windowWeightCount(nWindow);
    for (int32_t x = 0; x < nDestinationWidth; x++)
    {
        const uint8_t* pPixel = pSource + pStarts[x] * 4;
        const int16_t* pGroup = pWeights + x * nWeightCount;
        // One lane for each of the 4 channels.
        int32x4_t aSum = vdupq_n_s32(constRounding);

        // The 4 taps of a group start at 0, 1, 8 and 9.
        for (int32_t nTap = 0; nTap < nWindow; nTap += 4)
        {
            const uint8x16_t aBytes = vld1q_u8(pPixel);
            const int16x8_t aLow = lowHalf(aBytes);
            const int16x8_t aHigh = highHalf(aBytes);
            aSum = vmlal_n_s16(aSum, vget_low_s16(aLow), pGroup[0]);
            aSum = vmlal_high_n_s16(aSum, aLow, pGroup[1]);
            aSum = vmlal_n_s16(aSum, vget_low_s16(aHigh), pGroup[8]);
            aSum = vmlal_high_n_s16(aSum, aHigh, pGroup[9]);
            pPixel += 16;
            pGroup += 16;
        }

        vst1_lane_u32(reinterpret_cast<uint32_t*>(pDestination + x * 4),
                      vreinterpret_u32_u8(toBytes(aSum, aSum)), 0);
    }
}

void blendRowsN32NEON(const uint8_t* const* pSourceRows, const int16_t* pWeights, int32_t nRowCount,
                      uint8_t* pDestination, int32_t nWidth)
{
    const int32_t nBytes = nWidth * 4;
    int32_t nOffset = 0;
    // 16 bytes at a time, with the sums in registers while all the rows are added.
    for (; nOffset + 16 <= nBytes; nOffset += 16)
    {
        int32x4_t aSum0 = vdupq_n_s32(constRounding);
        int32x4_t aSum1 = aSum0;
        int32x4_t aSum2 = aSum0;
        int32x4_t aSum3 = aSum0;
        for (int32_t j = 0; j < nRowCount; j++)
        {
            const int16_t nWeight = pWeights[j];
            const uint8x16_t aBytes = vld1q_u8(pSourceRows[j] + nOffset);
            const int16x8_t aLow = lowHalf(aBytes);
            const int16x8_t aHigh = highHalf(aBytes);
            aSum0 = vmlal_n_s16(aSum0, vget_low_s16(aLow), nWeight);
            aSum1 = vmlal_high_n_s16(aSum1, aLow, nWeight);
            aSum2 = vmlal_n_s16(aSum2, vget_low_s16(aHigh), nWeight);
            aSum3 = vmlal_high_n_s16(aSum3, aHigh, nWeight);
        }
        vst1q_u8(pDestination + nOffset,
                 vcombine_u8(toBytes(aSum0, aSum1), toBytes(aSum2, aSum3)));
    }

    for (; nOffset < nBytes; nOffset++)
    {
        int32_t nSum = constRounding;
        for (int32_t j = 0; j < nRowCount; j++)
            nSum += pWeights[j] * pSourceRows[j][nOffset];
        pDestination[nOffset] = toByte(nSum);
    }
}

void boxQuarterRowN32NEON(const uint8_t* const* pSourceRows, uint8_t* pDestination,
                          int32_t nDestinationWidth)
{
    int32_t x = 0;
    // 8 destination pixels at a time, from 32 source pixels in each of the 4 rows.
    for (; x + 8 <= nDestinationWidth; x += 8)
    {
        // For each channel, the sums of pairs of source pixels, of pixels 0..15 and of 16..31. The
        // largest sum, 8 times 255, fits in 16 bits.
        uint16x8_t aLow[4] = {};
        uint16x8_t aHigh[4] = {};
        for (int32_t nRow = 0; nRow < 4; nRow++)
        {
            const uint8_t* pRow = pSourceRows[nRow] + x * 16;
            // The loads separate the channels.
            const uint8x16x4_t aFirst = vld4q_u8(pRow);
            const uint8x16x4_t aSecond = vld4q_u8(pRow + 64);
            for (int32_t c = 0; c < 4; c++)
            {
                aLow[c] = vpadalq_u8(aLow[c], aFirst.val[c]);
                aHigh[c] = vpadalq_u8(aHigh[c], aSecond.val[c]);
            }
        }
        uint8x8x4_t aOut;
        for (int32_t c = 0; c < 4; c++)
        {
            // Adding the pairs of pairs gives the sum of the 4x4 block of each destination pixel,
            // and the rounding shift (sum + 8) >> 4.
            aOut.val[c] = vmovn_u16(vrshrq_n_u16(vpaddq_u16(aLow[c], aHigh[c]), 4));
        }
        vst4_u8(pDestination + x * 4, aOut);
    }

    for (int32_t i = x * 4; i < nDestinationWidth * 4; i += 4)
    {
        for (int32_t c = 0; c < 4; c++)
        {
            int32_t nSum = 0;
            for (int32_t nRow = 0; nRow < 4; nRow++)
            {
                const uint8_t* pBlock = pSourceRows[nRow] + 4 * i + c;
                nSum += pBlock[0] + pBlock[4] + pBlock[8] + pBlock[12];
            }
            pDestination[i + c] = uint8_t((nSum + 8) >> 4);
        }
    }
}
}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
