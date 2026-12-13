#!/bin/bash
# -*- Mode: sh; tab-width: 4; indent-tabs-mode: nil; fill-column: 100 -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
# Builds online against the prebuilt engine in the development image. Runs once when the dev
# container is created, and can be run again by hand.
#
# Online compiles against the engine's COKit headers, so the checkout has to be at the commit the
# engine was built from: a checkout one day newer already failed to compile. When the checkout
# is at another commit and has no local changes, this script creates the branch "work" at the
# engine's commit and switches to it. Gerrit takes changes based on that commit.

set -euo pipefail

ENGINE=${COOL_ENGINE:-/opt/engine}
cd "$(dirname "$0")/.."

ENGINE_COMMIT=$(cat "$ENGINE/.online-commit")

if [ "$(git rev-parse HEAD)" != "$ENGINE_COMMIT" ]; then
    if ! git cat-file -e "$ENGINE_COMMIT^{commit}" 2>/dev/null; then
        git fetch --depth 1 origin "$ENGINE_COMMIT" || true
    fi
    if ! git cat-file -e "$ENGINE_COMMIT^{commit}" 2>/dev/null; then
        echo "The engine was built from $ENGINE_COMMIT, which this clone does not have."
        echo "Fetch it, or rebuild the dev container to get a newer engine."
        exit 1
    elif [ -n "$(git status --porcelain --untracked-files=no)" ]; then
        echo "The engine was built from $ENGINE_COMMIT, but this checkout is at $(git rev-parse HEAD)"
        echo "and has local changes, so it is left as it is. If the build fails, commit your work and"
        echo "rebase it on $ENGINE_COMMIT."
    else
        echo "Switching to the branch \"work\" at $ENGINE_COMMIT, the commit the engine was built from."
        git switch -C work "$ENGINE_COMMIT"
    fi
fi

BUNDLE=
if [ "${CODESPACES:-}" = true ]; then
    # The Codespaces tunnel serves at most 1500 requests a minute on a port, and the debug build
    # loads each browser source file separately, which is more than that. Bundled, the browser
    # code is a handful of files.
    BUNDLE=--enable-bundle

    # The tunnel passes requests on with "Host: localhost:9980", so coolwsd learns its public
    # address from server_name. The page that frames the editor is on that address too.
    HOST="$CODESPACE_NAME-9980.$GITHUB_CODESPACES_PORT_FORWARDING_DOMAIN"
    if ! grep -q "^export RUN_EXTRA=" ~/.bashrc 2>/dev/null; then
        echo "export RUN_EXTRA=\"--o:server_name=$HOST" \
             "--o:net.content_security_policy='frame-ancestors https://$HOST'\"" >> ~/.bashrc
    fi
fi

./autogen.sh
./configure --enable-debug $BUNDLE --disable-cypress --with-lo-builddir="$ENGINE"
make -j "$(nproc)"

echo
echo "Online is built. Start it with:  make run"
echo "then open the document picker it prints (port 9980)."
