#!/usr/bin/env bash
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

# Copy the scripts and style sheets of an unbundled browser build into an app.
#
# The environment variable ENABLE_BUNDLE holds the value that configure chose, true or false.
# When it is false, bundle.js, bundle.css and initialization.js are empty, and cool.html loads
# every script and style sheet as a file of its own, by a path relative to cool.html. These files
# are the *.js and *.css files at the top of browser/dist, the compiled sources in src and the npm
# libraries in node_modules.
#
# When ENABLE_BUNDLE is true the script copies nothing.

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "Usage: $0 BROWSER_DIST_DIRECTORY DIRECTORY_OF_COOL_HTML" >&2
    exit 1
fi

DIST="$1"
DESTINATION="$2"

case "${ENABLE_BUNDLE:-}" in
    true)
        exit 0
        ;;
    false)
        ;;
    *)
        echo "error: ENABLE_BUNDLE is not true or false. Run ./config.status at the top of the build tree to regenerate Config.xcconfig." >&2
        exit 1
        ;;
esac

# -L copies the file itself where browser/dist holds a symbolic link into the source tree.
rsync -aL "$DIST"/*.js "$DIST"/*.css "$DIST/src" "$DIST/node_modules" "$DESTINATION/"
