#!/bin/sh
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# invocation for coverity to collect c/c++ and javascript
# The analysis models live in coverity-model.cpp beside this script.

set -e
cd "$(dirname "$0")/.."

# Deliberately a few modules from the bottom of the dependency graph, so the
# warnings each newly added module brings can be judged on their own.
ENGINE_MODULES="sal salhelper store registry unoidl xmlreader cppu cppuhelper ucbhelper i18nlangtag comphelper basegfx tools sax configmgr unotools i18nutil sot svl package i18npool hwpfilter xmlscript binaryurp remotebridges io"

online_include='browser/(src|admin|welcome)'
engine_include="engine/($(echo "$ENGINE_MODULES" | tr ' ' '|'))/"

# Both capture runs add to cov-int, so remove it once here.
rm -rf cov-int

# Capture watches for compiler invocations, so an already-built tree gives it
# nothing to see. Delete only the object files of these modules. Each library
# keeps its record of exported symbols, so cppumaker and the generated UNO
# headers stay as they are, and the make below only compiles these modules again.
for m in $ENGINE_MODULES; do
    rm -rf "engine/workdir/CxxObject/$m" "engine/workdir/CObject/$m"
done

# cov-emit stops on a suppressible assertion when it meets the _ostr and
# _ustr string literal operators, which take a class type as a template
# parameter. The number is the frontend source line its own message names:
# "emit-types.cpp:1519: Attempting to initialize an entity of type
# rtl::OUStringLiteral<1ul> const with a constant of type char16_t const [1]".
export COVERITY_SUPPRESS_ASSERT=1519

# A full make, not "make <module>". The per-module target builds only that one
# module, not the generated headers it needs.
coverity capture --dir cov-int --language c-family \
    --file-include-regex "$engine_include" \
    -- make -C engine

make clean

coverity capture --dir cov-int --language c-family --language javascript \
    --file-include-regex "$online_include" \
    -- make -j `nproc`
