# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t; fill-column: 100 -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,sw_htmlimport_mathml))

$(eval $(call gb_CppunitTest_use_common_precompiled_header,sw_htmlimport_mathml))

$(eval $(call gb_CppunitTest_add_exception_objects,sw_htmlimport_mathml, \
	sw/qa/extras/htmlimport/htmlimport_mathml \
))

$(eval $(call gb_CppunitTest_use_libraries,sw_htmlimport_mathml, \
	comphelper \
	cppu \
	cppuhelper \
	editeng \
	i18nlangtag \
	sal \
	sfx \
	sot \
	subsequenttest \
	svl \
	svt \
	sw \
	swqahelper \
	test \
	tl \
	unotest \
	utl \
	vcl \
))

$(eval $(call gb_CppunitTest_use_externals,sw_htmlimport_mathml,\
	boost_headers \
	libxml2 \
))

$(eval $(call gb_CppunitTest_set_include,sw_htmlimport_mathml,\
	-I$(SRCDIR)/sw/inc \
	-I$(SRCDIR)/sw/source/core/inc \
	-I$(SRCDIR)/sw/source/uibase/inc \
	-I$(SRCDIR)/sw/qa/inc \
	$$(INCLUDE) \
))

$(eval $(call gb_CppunitTest_use_api,sw_htmlimport_mathml,\
	udkapi \
	offapi \
	oovbaapi \
))

$(eval $(call gb_CppunitTest_use_ure,sw_htmlimport_mathml))
$(eval $(call gb_CppunitTest_use_vcl,sw_htmlimport_mathml))

$(eval $(call gb_CppunitTest_use_rdb,sw_htmlimport_mathml,services))

$(eval $(call gb_CppunitTest_use_custom_headers,sw_htmlimport_mathml,\
	officecfg/registry \
))

$(eval $(call gb_CppunitTest_use_configuration,sw_htmlimport_mathml))

$(eval $(call gb_CppunitTest_use_more_fonts,sw_htmlimport_mathml))

# vim: set noet sw=4 ts=4:
