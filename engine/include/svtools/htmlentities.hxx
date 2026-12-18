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

#include <sal/config.h>

#include <com/sun/star/beans/Pair.hpp>
#include <cpo/uno/Sequence.hxx>
#include <rtl/ustring.hxx>
#include <svtools/svtdllapi.h>

namespace svtools
{
/// Return all 2125 HTML5 / MathML named character references as (name, replacement) pairs.
SVT_DLLPUBLIC const cpo::uno::Sequence<css::beans::Pair<OUString, OUString>>& getHTML5Entities();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
