# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t; fill-column: 100 -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,xmloff_python))

$(eval $(call gb_CppunitTest_use_externals,xmloff_python,\
	boost_headers \
	libxml2 \
))

$(eval $(call gb_CppunitTest_add_exception_objects,xmloff_python, \
	xmloff/qa/unit/python \
))

$(eval $(call gb_CppunitTest_use_libraries,xmloff_python, \
	comphelper \
	cppu \
	cppuhelper \
	sal \
	subsequenttest \
	test \
	unotest \
	utl \
	tl \
))

$(eval $(call gb_CppunitTest_use_sdk_api,xmloff_python))

$(eval $(call gb_CppunitTest_use_ure,xmloff_python))
$(eval $(call gb_CppunitTest_use_vcl,xmloff_python))

$(eval $(call gb_CppunitTest_use_rdb,xmloff_python,services))

$(eval $(call gb_CppunitTest_use_configuration,xmloff_python))

$(eval $(call gb_CppunitTest_use_packages,xmloff_python,scripting_scriptproviderforpython))
$(call gb_CppunitTest_get_target,xmloff_python): \
	UNO_SERVICES += $(SRCDIR)/scripting/source/pyprov/scriptproviderforpython.rdb

$(eval $(call gb_CppunitTest_use_components,xmloff_python,\
	pyuno/source/loader/pythonloader \
))

# vim: set noet sw=4 ts=4:
