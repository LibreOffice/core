# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,filter_hwpx))

$(eval $(call gb_CppunitTest_add_exception_objects,filter_hwpx,\
    filter/qa/cppunit/hwpx/test_hwpx \
))

$(eval $(call gb_CppunitTest_use_libraries,filter_hwpx,\
    comphelper \
    cppu \
    cppuhelper \
    sal \
    salhelper \
    subsequenttest \
    test \
    tl \
    ucbhelper \
    unotest \
    utl \
    vcl \
))

$(eval $(call gb_CppunitTest_use_sdk_api,filter_hwpx))

$(eval $(call gb_CppunitTest_use_ure,filter_hwpx))
$(eval $(call gb_CppunitTest_use_vcl,filter_hwpx))

$(eval $(call gb_CppunitTest_use_components,filter_hwpx,\
    configmgr/source/configmgr \
    framework/util/fwk \
    filter/source/hwpx/hwpxfilter \
    i18npool/util/i18npool \
    package/source/xstor/xstor \
    package/util/package2 \
    ucb/source/core/ucb1 \
    ucb/source/ucp/file/ucpfile1 \
))

$(eval $(call gb_CppunitTest_use_configuration,filter_hwpx))

$(eval $(call gb_CppunitTest_use_externals,filter_hwpx,\
    boost_headers \
    libxml2 \
))

# vim: set noet sw=4 ts=4:
