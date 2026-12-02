# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#*************************************************************************
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
#*************************************************************************

$(eval $(call gb_CppunitTest_CppunitTest,editeng_rtf))

$(eval $(call gb_CppunitTest_add_exception_objects,editeng_rtf, \
    editeng/qa/rtf/rtf \
))

$(eval $(call gb_CppunitTest_use_libraries,editeng_rtf, \
    basegfx \
    comphelper \
    cppu \
    cppuhelper \
    docmodel \
    drawinglayercore \
    drawinglayer \
    editeng \
    i18nlangtag \
    i18nutil \
    lng \
    sal \
    salhelper \
    sax \
    sot \
    sfx \
    svl \
    svt \
    test \
    tk \
    tl \
    ucbhelper \
    unotest \
    utl \
    vcl \
    xo \
))

$(eval $(call gb_CppunitTest_use_externals,editeng_rtf,\
    boost_headers \
    icuuc \
    libxml2 \
    yrs \
))

$(eval $(call gb_CppunitTest_set_include,editeng_rtf,\
    -I$(SRCDIR)/editeng/inc \
    -I$(SRCDIR)/editeng/source/editeng \
    $$(INCLUDE) \
))

$(eval $(call gb_CppunitTest_use_sdk_api,editeng_rtf))

$(eval $(call gb_CppunitTest_use_ure,editeng_rtf))
$(eval $(call gb_CppunitTest_use_vcl,editeng_rtf))

$(eval $(call gb_CppunitTest_use_rdb,editeng_rtf,services))

$(eval $(call gb_CppunitTest_use_configuration,editeng_rtf))

$(eval $(call gb_CppunitTest_use_more_fonts,editeng_rtf))

# vim: set noet sw=4 ts=4:
