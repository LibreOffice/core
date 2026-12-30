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

#include <string_view>

#include <boost/property_tree/ptree_fwd.hpp>

#include <comphelper/comphelperdllapi.h>

namespace comphelper
{
/// Throws boost::property_tree::json_parser_error when rJson is not well-formed, or has too many
/// levels of arrays and objects.
COMPHELPER_DLLPUBLIC boost::property_tree::ptree readJson(std::string_view rJson);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
