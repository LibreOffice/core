#!/usr/bin/env bash
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# Remove the <lang>.lproj folders of a built Settings.bundle whose language is not in
# engine/distro-configs/Langs.conf.
#
# A folder stays when Langs.conf lists its language, or lists the language alone for a folder with
# a region, as nb does for nb-NO.lproj. Apple spells some languages differently: en.lproj is en-US,
# zh-Hans.lproj is zh-CN and zh-Hant.lproj is zh-TW. Without Langs.conf (a dist tarball) every
# folder stays.
#
# A folder whose name has a variant of 5 to 8 characters, such as ca-valencia.lproj or
# ca@valencia.lproj, goes in every case, because Apple's language IDs have no variant and App Store
# Connect rejects such a folder.
#
# Usage: filter-settings-bundle-languages.sh <Langs.conf> <Settings.bundle>

set -euo pipefail

langs_conf=$1
bundle=$2

langs=
if test -f "$langs_conf"; then
    langs=$(sed -n 's/^--with-lang=//p' "$langs_conf")
fi

for dir in "$bundle"/*.lproj; do
    test -d "$dir" || continue
    lang=$(basename "$dir" .lproj)
    case $lang in
        Base) continue ;;
        en) tag=en-US ;;
        zh-Hans) tag=zh-CN ;;
        zh-Hant) tag=zh-TW ;;
        *) tag=$lang ;;
    esac
    if echo "$tag" | tr '@-' '\n\n' | awk 'NR > 1 && length >= 5 { v = 1 } END { exit !v }'; then
        rm -rf "$dir"
        continue
    fi
    test -n "$langs" || continue
    case " $langs " in
        *" $tag "*) continue ;;
    esac
    case $tag in
        [a-z][a-z]-[A-Z][A-Z] | [a-z][a-z][a-z]-[A-Z][A-Z])
            case " $langs " in
                *" ${tag%-*} "*) continue ;;
            esac
            ;;
    esac
    rm -rf "$dir"
done
