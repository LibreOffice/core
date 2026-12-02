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

$(eval $(call gb_Module_Module,gbuild))

# The online sources.  In the monorepo they sit right above the engine sources,
# but a build from the distribution tarball (which ships no engine) is pointed
# at an engine build tree elsewhere and passes its own source directory in as
# ONLINE.SRCDIR, the same way it passes ONLINE.BUILDDIR.
online_srcdir := $(or $(ONLINE.SRCDIR),$(SRCDIR)/..)

# gbuild finds a precompiled header source only by its path from the engine sources, so the
# libraries use one only when the online sources are right above the engine sources.
online_pch_dir := $(if $(filter $(realpath $(SRCDIR)/..),$(realpath $(online_srcdir))),../gbuild/pch)

# Poco static libraries that get linked whole-archive, to keep Poco's static
# initialisers and factory registrations:
online_poco_whole_libs := \
    PocoNetSSL \
    PocoCrypto \
    PocoNet \
    PocoZip \
    PocoUtil \
    PocoJSON \
    PocoXML \
    PocoFoundation

online_executables := \
    clientnb \
    coconvert \
    connect \
    coolbench \
    coolconfig \
    coolconvert \
    coolforkit-caps \
    coolforkit-ns \
    coolmap \
    coolmount \
    coolsocketdump \
    coolstress \
    coolwsd \
    lokitclient

online_static_libraries := \
    dummytraceevent \
    forkit \
    forkitmain \
    globals \
    kitglobals \
    shared \
    simd \
    wsd \
    wsdglobals

$(eval $(call gb_Module_add_targets,gbuild, \
    $(addprefix Executable_,$(online_executables)) \
    $(addprefix StaticLibrary_,$(online_static_libraries)) \
))

# configure puts the warnings that depend on the compiler and the target into WARNING_CXXFLAGS,
# forwarded here as ONLINE.WARNING_CXXFLAGS.
$(foreach exe,$(online_executables), \
    $(eval $(call gb_Executable_add_cxxflags,$(exe),$(ONLINE.WARNING_CXXFLAGS))))
$(foreach lib,$(online_static_libraries), \
    $(eval $(call gb_StaticLibrary_add_cxxflags,$(lib),$(ONLINE.WARNING_CXXFLAGS))))

# vim: set noet sw=4 ts=4:
