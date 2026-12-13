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
# Builds the engine for the development image. Runs as root in a plain ubuntu:24.04 container,
# the same release the image is based on, with these mounts:
#
#   /opt/engine   an empty directory that receives the built and pruned engine
#   /ccache       optional, a ccache directory kept between runs
#   /tarballs     optional, the downloaded external tarballs kept between runs
#
# The engine is built at /opt/engine because its config_host.mk records absolute paths, and the
# image keeps it at that path. It is a release build without debug information, which keeps the
# build under the disk and time limits of a GitHub-hosted runner.
#
# Environment:
#   ONLINE_REPO, ONLINE_REF   what to clone (default: Gerrit, main)
#   ENGINE_BUILD_SECONDS      stop make after this long, so a time-limited job can still save
#                             its ccache; the next run continues from the cache (default: no limit)
#
# Results in /opt/engine: the pruned engine, .online-commit (the commit it was built from) and
# .runtime-packages (the Ubuntu packages that hold the shared libraries it loads).

set -euo pipefail
trap 'echo "build-engine.sh failed at line $LINENO" >&2' ERR

ONLINE_REPO=${ONLINE_REPO:-https://gerrit.collaboraoffice.com/online}
ONLINE_REF=${ONLINE_REF:-main}
ENGINE=/opt/engine
HERE=$(cd "$(dirname "$0")" && pwd)

export DEBIAN_FRONTEND=noninteractive
sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/ubuntu.sources
apt-get update
apt-get build-dep -y libreoffice
# These tools are needed by the engine build but are not in the build dependencies of the Ubuntu
# package: meson and ninja build the bundled HarfBuzz, and configure fetches the external tarballs
# with curl. The rest come from the package list the old Gitpod image installed.
apt-get install -y git ca-certificates file ccache meson ninja-build curl nasm libkrb5-dev zip unzip

# The engine build does not run as root. Ubuntu images carry the user "ubuntu" with uid 1000, the
# uid of the dev container user, so the engine tree stays writable in the image.
# The caches restored from an earlier run belong to the user that restored them, so the files in
# them change owner too.
mkdir -p "$ENGINE" /ccache /tarballs
chown ubuntu:ubuntu "$ENGINE"
chown -R ubuntu:ubuntu /ccache /tarballs
[ -z "$(ls -A "$ENGINE")" ] || { echo "$ENGINE is not empty" >&2; exit 1; }

runuser -u ubuntu -- env ONLINE_REPO="$ONLINE_REPO" ONLINE_REF="$ONLINE_REF" \
    ENGINE_BUILD_SECONDS="${ENGINE_BUILD_SECONDS:-}" CCACHE_DIR=/ccache CCACHE_MAXSIZE=6G \
    HERE="$HERE" ENGINE="$ENGINE" bash -euo pipefail -c '
    git clone --depth 1 --branch "$ONLINE_REF" "$ONLINE_REPO" /tmp/online
    git -C /tmp/online rev-parse HEAD > /tmp/online-commit
    mv /tmp/online/engine/* /tmp/online/engine/.[!.]* "$ENGINE"/
    rm -rf /tmp/online
    mv /tmp/online-commit "$ENGINE/.online-commit"

    cd "$ENGINE"
    ./autogen.sh --with-distro=CPLinux-LOKit-Dev --disable-dbgutil --disable-symbols \
        --with-external-tar=/tarballs
    ccache --zero-stats
    if [ -n "$ENGINE_BUILD_SECONDS" ]; then
        timeout --signal=INT "$ENGINE_BUILD_SECONDS" make build
    else
        make build
    fi
    ccache --show-stats
    bash "$HERE/prune-engine.sh" "$ENGINE"
'

# The shared libraries instdir loads from the system, as Ubuntu package names. readelf lists the
# libraries each file names directly, and the system ones are those found in the system library
# folder. A package may record the file under /lib or under /usr/lib, so dpkg is given a pattern
# that matches both. The packages these libraries depend on come in through apt.
LIBDIR=/usr/lib/x86_64-linux-gnu
find "$ENGINE/instdir" -type f \( -name '*.so' -o -name '*.so.*' -o -name 'soffice.bin' \) \
    -print0 | xargs -0 -r readelf -d > /tmp/dynamic-sections 2>/dev/null || true
sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p' /tmp/dynamic-sections | sort -u > /tmp/needed
while read -r name; do
    [ -e "$LIBDIR/$name" ] || continue
    file=$(basename "$(realpath "$LIBDIR/$name")")
    package=$(dpkg -S "*/x86_64-linux-gnu/$file" 2>/dev/null | head -n 1 | cut -d: -f1) || true
    if [ -n "$package" ]; then echo "$package"; else echo "no package holds $file" >&2; fi
done < /tmp/needed | sort -u > "$ENGINE/.runtime-packages"
echo "runtime packages: $(tr '\n' ' ' < "$ENGINE/.runtime-packages")"
test -s "$ENGINE/.runtime-packages"

echo "engine built from $(cat "$ENGINE/.online-commit")"
