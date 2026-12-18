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
#include <xparsmlbase.hxx>
#include <svtools/htmlentities.hxx>

namespace starmathdatabase
{
const ::cpo::uno::Sequence<::css::beans::Pair<OUString, OUString>>& getCustomMathmlHtmlEntities()
{
    return svtools::getHTML5Entities();
}
}

static ::css::beans::Pair<::rtl::OUString, ::rtl::OUString>
    icustomMathmlHtmlEntitiesNamesExportData[2] = {
        // clang-format off
        { u"&sigma;"_ustr, u"\u03C3"_ustr},
        { u"&infin;"_ustr, u"\u221E"_ustr}
        // clang-format on
    };
namespace starmathdatabase
{
const ::cpo::uno::Sequence<::css::beans::Pair<::rtl::OUString, ::rtl::OUString>>&
getCustomMathmlHtmlEntitiesExport()
{
    static const ::cpo::uno::Sequence<::css::beans::Pair<::rtl::OUString, ::rtl::OUString>>
        gEntities(icustomMathmlHtmlEntitiesNamesExportData, 2);
    return gEntities;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
