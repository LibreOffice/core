# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,vcl_win))

$(eval $(call gb_CppunitTest_add_exception_objects,vcl_win, \
	vcl/qa/cppunit/win/win \
))

$(eval $(call gb_CppunitTest_use_libraries,vcl_win, \
	basegfx \
	sal \
	test \
	unotest \
	vcl \
))

$(eval $(call gb_CppunitTest_use_sdk_api,vcl_win))

$(eval $(call gb_CppunitTest_use_ure,vcl_win))
$(eval $(call gb_CppunitTest_use_vcl_non_headless,vcl_win))

$(eval $(call gb_CppunitTest_use_components,vcl_win,\
	configmgr/source/configmgr \
	i18npool/util/i18npool \
))

$(eval $(call gb_CppunitTest_use_configuration,vcl_win))

$(eval $(call gb_CppunitTest_use_more_fonts,vcl_win))

# vim: set noet sw=4 ts=4:
