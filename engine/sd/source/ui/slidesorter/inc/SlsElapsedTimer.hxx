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

#pragma once

#include <chrono>

namespace sd::slidesorter
{
/** A monotonic clock that starts at construction. getElapsedTime returns the seconds since then
    as a double. */
class ElapsedTimer
{
public:
    ElapsedTimer()
        : maStart(std::chrono::steady_clock::now())
    {
    }

    double getElapsedTime() const
    {
        const std::chrono::duration<double> aElapsed(std::chrono::steady_clock::now() - maStart);
        return aElapsed.count();
    }

private:
    std::chrono::steady_clock::time_point maStart;
};

} // end of namespace sd::slidesorter

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
