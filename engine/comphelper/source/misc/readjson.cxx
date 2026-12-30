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

#include <sal/config.h>

#include <sstream>
#include <string>

#include <boost/property_tree/json_parser.hpp>

#include <comphelper/readjson_with_boost.hxx>

namespace
{
constexpr int MAX_JSON_LEVELS = 100;

bool hasTooManyLevels(std::string_view rJson)
{
    int nLevels = 0;
    bool bInString = false;
    // read_json skips three bytes when the first one is that of a byte order mark.
    const size_t nStart = !rJson.empty() && rJson[0] == '\xEF' ? 3 : 0;
    for (size_t i = nStart; i < rJson.size(); ++i)
    {
        const char c = rJson[i];
        if (c == '"')
            bInString = !bInString;
        else if (bInString)
        {
            // An escaped quote does not end the string.
            if (c == '\\')
                ++i;
        }
        else if (c == '[' || c == '{')
        {
            if (++nLevels > MAX_JSON_LEVELS)
                return true;
        }
        else if (c == ']' || c == '}')
            --nLevels;
    }
    return false;
}
}

namespace comphelper
{
boost::property_tree::ptree readJson(std::string_view rJson)
{
    if (hasTooManyLevels(rJson))
        throw boost::property_tree::json_parser_error("too many levels", "", 0);

    std::stringstream aStream{ std::string(rJson) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
