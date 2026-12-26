# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,hwp3_test_hwp3))

$(eval $(call gb_CppunitTest_add_exception_objects,hwp3_test_hwp3, \
    filter/qa/cppunit/hwp3/test_hwp3 \
))

$(eval $(call gb_CppunitTest_use_libraries,hwp3_test_hwp3, \
    ucbhelper \
    comphelper \
    cppu \
    cppuhelper \
    sal \
    test \
    unotest \
))

$(eval $(call gb_CppunitTest_use_sdk_api,hwp3_test_hwp3))

$(eval $(call gb_CppunitTest_use_ure,hwp3_test_hwp3))
$(eval $(call gb_CppunitTest_use_vcl,hwp3_test_hwp3))

$(eval $(call gb_CppunitTest_use_components,hwp3_test_hwp3,\
    configmgr/source/configmgr \
    framework/util/fwk \
    filter/source/hwp/hwp3/hwp3 \
    ucb/source/core/ucb1 \
    ucb/source/ucp/file/ucpfile1 \
))

$(eval $(call gb_CppunitTest_use_configuration,hwp3_test_hwp3))

# vim: set noet sw=4 ts=4:
