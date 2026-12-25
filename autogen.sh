#! /usr/bin/env bash

srcdir=$(cd "$(dirname "$0")" && pwd)

# In a separate build directory, everything is generated there, not in the source tree.
run=()
srcdir_arg=
if ! [ "$srcdir" -ef . ]; then
    run=("$srcdir/scripts/autotools-builddir")
    srcdir_arg="--srcdir=$srcdir"
fi

function failed {
    cat << EOF 1>&2

Result: $1 failed

Please try running the commands from autogen.sh manually, and fix errors.
EOF
    exit 1
}

case `uname -s` in
Linux|FreeBSD|MINGW*|MSYS*)
    "${run[@]}" libtoolize || failed "libtool"
    ;;
Darwin)
    "${run[@]}" libtoolize 2>/dev/null || "${run[@]}" glibtoolize 2>/dev/null || {
        echo "Can't find libtoolize or glibtoolize. Use lode or install it yourself." >&2
        failed libtoolize
    }
    ;;
esac

"${run[@]}" aclocal || failed "aclocal"

"${run[@]}" autoheader || failed "autoheader"

"${run[@]}" automake --add-missing || failed "automake"

if [ -z "$srcdir_arg" ]; then
    autoreconf || failed "autoreconf"
else
    "${run[@]}" autoconf || failed "autoconf"
fi

abs_srcdir="$srcdir" "$srcdir/scripts/refresh-git-hooks" || failed "refresh-git-hooks"

if [ $# -gt 0 ]; then
    # If we got parameters, we can execute configure directly. An unknown --with or --enable
    # option stops configure, unless --best-effort asks for only a warning.
    option_checking=fatal
    args=()
    for arg in "$@"
    do
        if [ "$arg" = "--best-effort" ]; then
            option_checking=warn
        else
            args+=("$arg")
        fi
    done
    args+=("--enable-option-checking=$option_checking")
    [ -z "$srcdir_arg" ] || args+=("$srcdir_arg")

    echo -n "Result: All went OK, running ./configure "
    for arg in "${args[@]}"
    do
        echo -n "'${arg}' "
    done
    echo "now."
    ./configure "${args[@]}" || failed "configure"
    exit 0
fi

cat << EOF

Result: All went OK, please run ./configure ${srcdir_arg:+$srcdir_arg }(with the appropriate parameters) now.

EOF

# vim:set shiftwidth=4 softtabstop=4 expandtab:
