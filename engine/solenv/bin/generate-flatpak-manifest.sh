#!/usr/bin/env bash

# usage:
# SRCDIR=... solenv/bin/generate-flatpak-manifest.sh > com.collaboraoffice.Office.json

set -euo pipefail

SRCDIR=${SRCDIR:-$(dirname "$0")/../..}

# convert FOO := BAR$(MICRO) to export FOO=BAR$MICRO
source <(sed -e's#\([^ ]\{1,\}\) := #export \1=#g' ${SRCDIR}/download.lst | sed -e 's#[)(]##g')

subst=$(
    < ${SRCDIR}/../qt/flatpak/com.collaboraoffice.Office.json.in \
    grep -o '@[A-Z0-9_]*@' | while read var; do
        temp=${var:1:-1}
        echo -n " -e s/${var}/${!temp}/"
    done
)

exec sed ${subst} < "${SRCDIR}"/../qt/flatpak/com.collaboraoffice.Office.json.in
