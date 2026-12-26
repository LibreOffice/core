# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_Library_Library,hwp3))

$(eval $(call gb_Library_use_sdk_api,hwp3))

$(eval $(call gb_Library_use_libraries,hwp3,\
    comphelper \
    cppu \
    cppuhelper \
    sal \
    utl \
    tl \
))

$(eval $(call gb_Library_use_externals,hwp3,\
	zlib \
))

$(eval $(call gb_Library_set_precompiled_header,hwp3,filter/source/hwp/hwp3/precompiled_hwp))

ifeq ($(OS),WNT)

$(eval $(call gb_Library_use_system_win32_libs,hwp3,\
    ole32 \
    uuid \
))

endif

$(eval $(call gb_Library_set_componentfile,hwp3,filter/source/hwp/hwp3/hwp3,services))

$(eval $(call gb_Library_add_exception_objects,hwp3,\
    filter/source/hwp/hwp3/attributes \
    filter/source/hwp/hwp3/cspline \
    filter/source/hwp/hwp3/fontmap \
    filter/source/hwp/hwp3/formula \
    filter/source/hwp/hwp3/grammar \
    filter/source/hwp/hwp3/hbox \
    filter/source/hwp/hwp3/hcode \
    filter/source/hwp/hwp3/hfont \
    filter/source/hwp/hwp3/hgzip \
    filter/source/hwp/hwp3/hinfo \
    filter/source/hwp/hwp3/hiodev \
    filter/source/hwp/hwp3/hpara \
    filter/source/hwp/hwp3/hstream \
    filter/source/hwp/hwp3/hstyle \
    filter/source/hwp/hwp3/htags \
    filter/source/hwp/hwp3/hutil \
    filter/source/hwp/hwp3/hwpeq \
    filter/source/hwp/hwp3/hwpfile \
    filter/source/hwp/hwp3/hwpread \
    filter/source/hwp/hwp3/hwpreader \
    filter/source/hwp/hwp3/lexer \
    filter/source/hwp/hwp3/solver \
))

# vim: set noet sw=4 ts=4:
