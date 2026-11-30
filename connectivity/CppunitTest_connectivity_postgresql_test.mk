# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CppunitTest_CppunitTest,connectivity_postgresql_test))

$(eval $(call gb_CppunitTest_add_exception_objects,connectivity_postgresql_test, \
    connectivity/qa/connectivity/postgresql/postgresql \
))

$(eval $(call gb_CppunitTest_use_libraries,connectivity_postgresql_test, \
    cppu \
    sal \
    test \
    unotest \
))

$(eval $(call gb_CppunitTest_use_sdk_api,connectivity_postgresql_test))

$(eval $(call gb_CppunitTest_use_ure,connectivity_postgresql_test))
$(eval $(call gb_CppunitTest_use_vcl,connectivity_postgresql_test))

$(eval $(call gb_CppunitTest_use_rdbs,connectivity_postgresql_test,\
    services \
    postgresql-sdbc \
))

$(eval $(call gb_CppunitTest_use_configuration,connectivity_postgresql_test))

# vim: set noet sw=4 ts=4:
