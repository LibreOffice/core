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

#include <arraysum.hxx>

#ifdef LO_ARM64_NEON_AVAILABLE

#include <arm_neon.h>

#include <cmath>

// The same steps as the SSE2 version: 4 sums of 2 values each and the same final combination, so
// the values are added in the same order.

namespace sc::op
{
/** Kahan sum with NEON. */
LO_FORCE_INLINE void sumNEON(float64x2_t& sum, float64x2_t& err, float64x2_t value)
{
    const float64x2_t t = vaddq_f64(sum, value);
    // The lanes where |sum| >= |value|
    const uint64x2_t mask = vcgeq_f64(vabsq_f64(sum), vabsq_f64(value));
    // (a - t) + b, with a the one of the two that is larger by magnitude
    const float64x2_t a = vbslq_f64(mask, sum, value);
    const float64x2_t b = vbslq_f64(mask, value, sum);
    err = vaddq_f64(err, vaddq_f64(vsubq_f64(a, t), b));
    sum = t;
}

LO_FORCE_INLINE void sumNeumaier(double& sum, double& err, double value)
{
    const double t = sum + value;
    if (std::fabs(sum) >= std::fabs(value))
        err += (sum - t) + value;
    else
        err += (value - t) + sum;
    sum = t;
}

void executeNEON(size_t& i, size_t nSize, const double* pCurrent, double& outSum, double& outErr)
{
    // 8 values at a time, so the last one read is at i + 7.
    if (nSize <= i + 7)
        return;

    float64x2_t sum1 = vdupq_n_f64(0.0);
    float64x2_t err1 = vdupq_n_f64(0.0);
    float64x2_t sum2 = vdupq_n_f64(0.0);
    float64x2_t err2 = vdupq_n_f64(0.0);
    float64x2_t sum3 = vdupq_n_f64(0.0);
    float64x2_t err3 = vdupq_n_f64(0.0);
    float64x2_t sum4 = vdupq_n_f64(0.0);
    float64x2_t err4 = vdupq_n_f64(0.0);

    for (; i + 7 < nSize; i += 8)
    {
        sumNEON(sum1, err1, vld1q_f64(pCurrent));
        sumNEON(sum2, err2, vld1q_f64(pCurrent + 2));
        sumNEON(sum3, err3, vld1q_f64(pCurrent + 4));
        sumNEON(sum4, err4, vld1q_f64(pCurrent + 6));
        pCurrent += 8;
    }

    // Pairwise summation of the 4 Kahan sums: 1+2 and 3+4, then 1+3.
    sumNEON(sum1, err1, sum2);
    sumNEON(sum1, err1, err2);
    sumNEON(sum3, err3, sum4);
    sumNEON(sum3, err3, err4);
    sumNEON(sum1, err1, sum3);
    sumNEON(sum1, err1, err3);

    // Then the 2 lanes.
    double sums[2];
    double errs[2];
    vst1q_f64(sums, sum1);
    vst1q_f64(errs, err1);
    sumNeumaier(sums[0], errs[0], sums[1]);
    sumNeumaier(sums[0], errs[0], errs[1]);

    outSum = sums[0];
    outErr = errs[0];
}
}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
