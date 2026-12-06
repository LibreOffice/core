# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
# This file incorporates work covered by the following license notice:
#
#   Licensed to the Apache Software Foundation (ASF) under one or more
#   contributor license agreements. See the NOTICE file distributed
#   with this work for additional information regarding copyright
#   ownership. The ASF licenses this file to you under the Apache
#   License, Version 2.0 (the "License"); you may not use this file
#   except in compliance with the License. You may obtain a copy of
#   the License at http://www.apache.org/licenses/LICENSE-2.0 .
#

$(eval $(call gb_CppunitTest_CppunitTest,o3tl_tests))

$(eval $(call gb_CppunitTest_use_libraries,o3tl_tests,\
	sal \
))

# Needed for include/test/cppunitasserthelper.hxx
$(eval $(call gb_CppunitTest_use_sdk_api,o3tl_tests))

$(eval $(call gb_CppunitTest_add_exception_objects,o3tl_tests,\
	o3tl/qa/cow_wrapper_clients \
	o3tl/qa/test-cow_wrapper \
	o3tl/qa/test-enumarray \
	o3tl/qa/test-float_int_conversion \
	o3tl/qa/test-lru_map \
	o3tl/qa/test-numeric \
	o3tl/qa/test-safeint \
	o3tl/qa/test-sorted_vector \
	o3tl/qa/test-string_view \
	o3tl/qa/test-temporary \
	o3tl/qa/test-typed_flags \
	o3tl/qa/test-unit_conversion \
	o3tl/qa/test-vector_pool \
	o3tl/qa/test-hash_combine \
	o3tl/qa/BigEndianTypesTest \
))

# vim: set noet sw=4:
