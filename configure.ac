# -*- Mode: Autoconf; tab-width: 4; indent-tabs-mode: nil -*-
# Process this file with autoconf to produce a configure script.

AC_PREREQ([2.63])

AC_INIT([coolwsd], [26.04.7.1], [https://github.com/CollaboraOnline/online/issues], [coolwsd], [https://www.collaboraoffice.org/])
LT_INIT([shared, disable-static, dlopen])

AM_INIT_AUTOMAKE([1.10 foreign subdir-objects tar-pax -Wno-portability])

# Make silent build rules the default; pass --disable-silent-rules or
# build with "make V=1" to get the verbose command output.
AM_SILENT_RULES([yes])

# Drop the 'u' from automake's default 'cru' to silence the warning:
# "ar: `u' modifier ignored since `D' is the default (see `U')"
# Don't use 'crD' as the 'D' flag is GNU-specific and unsupported on macOS/FreeBSD.
AC_SUBST([ARFLAGS], [cr])

AC_CONFIG_MACRO_DIR([m4])

# We don't want to require pkg-config and PKG_CHECK_MODULES on macOS
# It may be missing, and then we'd generate broken shell code; but
# let's guard against accidental use.
m4_if(m4_esyscmd_s([uname -s]),Darwin,[m4_define([PKG_CHECK_MODULES],[AC_MSG_ERROR([It's not expected to use [PKG_CHECK_MODULES] on macOS, please fix configure.ac and make pkg-config a requirement if you really need it.])])],[])

COOLWSD_VERSION_MAJOR=`echo $VERSION | awk -F. '{print $1}'`
COOLWSD_VERSION_MINOR=`echo $VERSION | awk -F. '{print $2}'`
COOLWSD_VERSION_MICRO=`echo $VERSION | awk -F. '{print $3}'`
COOLWSD_VERSION_NANO=`echo $VERSION | awk -F. '{print $4}'`

ANDROID_PACKAGE_VERSIONCODE=
if test "$enable_androidapp" = "yes"; then
    AC_MSG_CHECKING([for Android package versionCode])
    if test -z "$with_android_package_versioncode" -o "$with_android_package_versioncode" = "no"; then
        ANDROID_PACKAGE_VERSIONCODE="1"
        AC_MSG_RESULT([not set, using $ANDROID_PACKAGE_VERSIONCODE])
    else
        COOLWSD_VERSION_MAJOR=`echo $with_android_package_versioncode | awk -F. '{print $1}'`
        COOLWSD_VERSION_MINOR=`echo $with_android_package_versioncode | awk -F. '{print $2}'`
        COOLWSD_VERSION_MICRO=`echo $with_android_package_versioncode | awk -F. '{print $3}'`
        COOLWSD_VERSION_NANO=`echo $with_android_package_versioncode | awk -F. '{print $4}' | awk -F- '{print $1}'`

        ANDROID_PACKAGE_VERSIONCODE=`echo $with_android_package_versioncode | awk -F- '{print $2}'`
        case "$ANDROID_PACKAGE_VERSIONCODE" in
            ''|*@<:@!0-9@:>@*)
                AC_MSG_ERROR([--with-android-package-versioncode should end in a dash followed by a build number, got "$with_android_package_versioncode"])
                ;;
        esac
        AC_MSG_RESULT([$ANDROID_PACKAGE_VERSIONCODE])
    fi
fi
AC_SUBST(ANDROID_PACKAGE_VERSIONCODE)

COOLWSD_VERSION_BUILD_ID=
AC_MSG_CHECKING([for build ID])
if test -n "$with_build_id"; then
    COOLWSD_VERSION_BUILD_ID=$with_build_id
    case "$COOLWSD_VERSION_BUILD_ID" in
        *@<:@!0-9@:>@*)
            AC_MSG_ERROR([--with-build-id should be numerical, got "$with_build_id"])
            ;;
    esac
    AC_MSG_RESULT([$COOLWSD_VERSION_BUILD_ID])
    COOLWSD_VERSION="$COOLWSD_VERSION_MAJOR.$COOLWSD_VERSION_MINOR.$COOLWSD_VERSION_MICRO.$COOLWSD_VERSION_NANO-$COOLWSD_VERSION_BUILD_ID"
else
    AC_MSG_RESULT([not set, skipping...])
    COOLWSD_VERSION="$COOLWSD_VERSION_MAJOR.$COOLWSD_VERSION_MINOR.$COOLWSD_VERSION_MICRO.$COOLWSD_VERSION_NANO"
fi

AC_SUBST([COOLWSD_VERSION_MAJOR])
AC_SUBST([COOLWSD_VERSION_MINOR])
AC_SUBST([COOLWSD_VERSION_MICRO])
AC_SUBST([COOLWSD_VERSION_NANO])
AC_SUBST([COOLWSD_VERSION_BUILD_ID])
AC_SUBST([COOLWSD_VERSION])

AC_DEFINE_UNQUOTED([COOLWSD_VERSION],[["$COOLWSD_VERSION"]],[Collabora Office WebSocket server version])
AC_DEFINE_UNQUOTED([COOLWSD_VERSION_MAJOR],[$COOLWSD_VERSION_MAJOR],[Collabora Office major version, for compile-time checks])

# The same as numbers, e.g. 26,4,7,0, for the version resource of the Windows app. Leading zeros go:
# 08 is not a number in C.
COOLWSD_FILEVERSION=`echo "$COOLWSD_VERSION_MAJOR.$COOLWSD_VERSION_MINOR.$COOLWSD_VERSION_MICRO.$COOLWSD_VERSION_NANO" | awk -F. '{printf "%d,%d,%d,%d", $1, $2, $3, $4}'`
AC_DEFINE_UNQUOTED([COOLWSD_FILEVERSION],[$COOLWSD_FILEVERSION],[Collabora Office version as numbers, for the Windows version resource])

# try to add a git hash for a version if we're developing
COOLWSD_VERSION_HASH="$COOLWSD_VERSION"
git_hash=`cd ${srcdir} && ( cat dist_git_hash 2> /dev/null || git log -1 --format=%h --abbrev=10 2> /dev/null )`
if test "z$git_hash" != "z"; then
   COOLWSD_VERSION_HASH=$git_hash
fi
AC_SUBST([COOLWSD_VERSION_HASH])

AC_DEFINE_UNQUOTED([COOLWSD_VERSION_HASH],[["$COOLWSD_VERSION_HASH"]],[Collabora Office git hash if present])

AC_CONFIG_SRCDIR([wsd/COOLWSD.cpp])

AC_DEFINE_UNQUOTED([COOLWSD_BUILDCONFIG],[["$ac_configure_args"]],[Options passed to configure script])

# this is a dummy header, autoheader adds all entries to it
# don't include config_unused.h anywhere!
AC_CONFIG_HEADERS([config_unused.h])

AM_CONDITIONAL([X86], [test "$host_cpu" = x86 || test "$host_cpu" = x86_64])

# Checks for programs.
AC_PROG_CXX
AC_PROG_CC
AC_PROG_LN_S

# override AC_PROG_CXX:
# avoid libtool from adding -rpath when linking
if test "$host_os" = "emscripten"; then
    hardcode_libdir_flag_spec=
    hardcode_libdir_flag_spec_CXX=
fi

# The macOS, iOS, Android and Windows apps compile their C/C++ with an external
# toolchain (Xcode, gradle+NDK, MSBuild) that ignores the flags this configure
# computes; only browser/* (JS) is built through this tree for them. So skip the
# host C/C++ capability probes (clang detection, -latomic, the hardening flags
# and the C++20 check) for those builds: they would only force a host C/C++
# compiler to exist and produce flags nothing here consumes. Qt and the
# emscripten/wasm build DO compile C++ through this tree, so they are not listed.
external_toolchain_app=no
if test "$enable_macosapp" = "yes" -o "$enable_iosapp" = "yes" \
     -o "$enable_androidapp" = "yes" -o "$enable_windowsapp" = "yes"; then
    external_toolchain_app=yes
fi

AC_LANG_PUSH([C++])

cxx_clang=false
if test "$external_toolchain_app" != "yes"; then
    AC_MSG_CHECKING([whether $CXX is actually Clang])
    AC_COMPILE_IFELSE([AC_LANG_SOURCE([[
        #if !defined __clang__
        #error
        #endif
        ]])],
        [AC_MSG_RESULT([yes])
         cxx_clang=true],
        [AC_MSG_RESULT([no])
         cxx_clang=false])
fi
AM_CONDITIONAL([CXX_CLANG], [test "$cxx_clang" = true])

# The Python 3 interpreter for the build scripts. Distributions that
# install only a versioned binary, such as python3.12 on FreeBSD, can
# pass PYTHON=... to configure.
AC_ARG_VAR([PYTHON], [Python 3 interpreter used by the build scripts])
AC_PATH_PROGS([PYTHON], [python3 python3.14 python3.13 python3.12 python3.11], [no])
if test "$PYTHON" = "no"; then
    AC_MSG_ERROR([python3 is needed to build])
fi

# check for python modules
for MODULE in lxml polib; do
    AC_MSG_CHECKING([for ${MODULE} for python3])
    if $PYTHON -c "import ${MODULE}" 2> /dev/null ; then
        AC_MSG_RESULT([yes])
    else
        AC_MSG_RESULT([no])
        # The Windows app builds the JS bits in this tree, so the modules are
        # needed there just like on Linux.
        AS_IF([test `uname -s` = Linux -o `uname -s` = FreeBSD -o `uname -s` = Darwin -o "$enable_windowsapp" = yes],
              [AC_MSG_ERROR([${MODULE} for python3 is needed. It might be in a package called python3-${MODULE}.])],
              [AC_MSG_WARN([${MODULE} for python3 is needed. It might be in a package called python3-${MODULE}. But
               if you are building the JS bits on another (Linux) machine, that doesn't matter])])
    fi
done

# Print the Windows forward-slash form of an existing Unix directory, for the
# Windows app build. Under Git Bash/MSYS2 cygpath does the conversion; under
# WSL there is no cygpath, but cmd.exe started in the directory reports its
# native path. The directory is entered first so a symlink (e.g. a symlink
# left by an out-of-tree engine build) is resolved at the OS level into a
# plain native path that msbuild/clang-cl can traverse.
UnixDirToWindows()
{
    if command -v cygpath >/dev/null 2>&1; then
        (cd "$1" && cygpath -m "`pwd -P`")
    else
        (cd "$1" && cmd.exe /c cd | tr '\\\\' '/' | tr -d '\r')
    fi
}

# On some platforms, std::atomic needs a helper library
if test "$external_toolchain_app" != "yes"; then
    AC_MSG_CHECKING([for the need of -latomic])
    AC_LINK_IFELSE([AC_LANG_SOURCE([
        #include <atomic>
        #include <cstdint>
        std::atomic<std::int64_t> v;
        int main() {
          return v;
        }
        ])],
                   [AC_MSG_RESULT([no])],
                   [AC_MSG_RESULT([yes])
                    LIBS="$LIBS -latomic"])
fi

# Declare options
AC_ARG_ENABLE([developer],
              AS_HELP_STRING([--enable-developer],
                             [Turn on a bundle of developer-friendly defaults:
                              a debug build, cypress tests, and unoptimized code
                              with debug symbols (-O0 -ggdb3). Each piece can
                              still be overridden by passing the matching option,
                              for example --disable-cypress.]))

AC_ARG_ENABLE([debug],
              AS_HELP_STRING([--enable-debug],
                             [Enable a debugging build]))

AC_ARG_ENABLE([python-compute],
              AS_HELP_STRING([--enable-python-compute],
                             [Broker Calc =PY() formulas to a Python compute service. Needs a
                              Core built with the python compute AddIn.]))

AC_ARG_ENABLE([hardening-flags],
              AS_HELP_STRING([--disable-hardening-flags],
                             [Disable detection and use of compiler hardening flags]))

AC_ARG_ENABLE([bundle],
              AS_HELP_STRING([--enable-bundle],
                             [Enable creating bundled JS and CSS even with --enable-debug]))

AC_ARG_ENABLE([debug-protocol],
    AS_HELP_STRING([--disable-debug-protocol],
        [Disables JS protocol logging by default, otherwise it is slaved to enable-debug.])
)

AC_ARG_ENABLE([browsersync],
              AS_HELP_STRING([--enable-browsersync],
                             [Don't copy files to the target directory but create the symlink to allow browsersync usage]))

AC_ARG_ENABLE([anonymization],
              AS_HELP_STRING([--enable-anonymization],
                             [Enable anonymization/obfuscation of user-data in logs]))

AC_ARG_ENABLE([iosapp],
              AS_HELP_STRING([--enable-iosapp],
                             [Use on a Mac where you will build the iOS app.]))

AC_ARG_WITH([iosapp-bundle-version],
            AS_HELP_STRING([--with-iosapp-bundle-version=23],
                           [Set the bundle version for the iOS app. If not set, we will count up starting from 1]),
,)

AC_ARG_WITH([iosapp-encryption-export-compliance-code],
            AS_HELP_STRING([--with-iosapp-encryption-export-compliance-code=d0dfadb4-8ce3-4700-9caf-8fc3544563bd],
                           [If you plan to upload the app to App Store Connect you must set the encryption export
                            compliance code you got from Apple when submitting encryption compliance documentation.
                            If not set, we will use our main app's key (which only works when uploading our app)]),
,)

AC_ARG_ENABLE([macosapp],
              AS_HELP_STRING([--enable-macosapp],
                             [Use on a Mac where you will build the macOS app.]))

AC_ARG_ENABLE([windowsapp],
              AS_HELP_STRING([--enable-windowsapp],
                             [Use in Git Bash/MSYS2 (or WSL2) on a Windows PC where you will build the
                              Windows app that works similarly to the iOS app, from the JavaScript and
                              the pseudo WebSocket message plumbing point of view.]))

AC_ARG_WITH([wasm-fallback],
              AS_HELP_STRING([--with-wasm-fallback=<path>],
                             [Build a COOL where the client can fall back to a WASM implementation if the connection to the server fails.
                              The path is where the WASM build of Online was done.]))

AC_ARG_WITH([wasm-additional-files],
              AS_HELP_STRING([--with-wasm-additional-files=<path>],
                             [Add more files to the in-memory WASM file system in online.wasm in addition to the ones from the WASM
                              build of Collabora Office. The files will be available in the WASM in-memory file system as pathnames
                              stripping the initial prefix <path> where they are on the build system. For instance, if you give
                              --with-wasm-additional-files=$HOME/our-sample-docs, and there is a file $HOME/our-sample-docs/temp/test.docx,
                              that will be available in the online.wasm as /temp/test.docx.]))

AC_ARG_WITH([iosapp-appicon],
              AS_HELP_STRING([--with-iosapp-appicon=<path>],
                             [Point to a directory containing an icon set or a .icon directory to use instead of the default empty one.]))

AC_ARG_WITH([iosapp-fonts],
              AS_HELP_STRING([--with-iosapp-fonts=<path>],
                             [Point to a directory containing .ttf or .otf files to be bundled in the iOS app (and
                              thus installed on the device for use of the LO core code).]))

AC_ARG_WITH([app-branding],
              AS_HELP_STRING([--with-app-branding=<path>],
                             [Point to a directory containing branding.css, branding.js and the images they reference,
                              to be bundled and used by the apps. The files are copied into "browser/dist"; the iOS
                              app bundles the directory as "Branding". Takes precedence over --enable-branding.]))

AC_ARG_ENABLE([branding],
              AS_HELP_STRING([--enable-branding@<:@=THEME@:>@],
                             [Apply a theme from browser/branding to browser/dist: CO-theme (Collabora Office),
                              CODE (Collabora Office Development Edition) or CODA (Collabora Office for Desktop).
                              Without THEME, the app builds get CODA and the rest CODE; a tree that builds the
                              server and the qt app gets CODE for the server and CODA for the app. Enabled by
                              default in debug builds and in every app build without the server, which is
                              Collabora Office in release builds too, but not for WASM or with
                              --with-app-branding. --disable-branding builds an unbranded tree.]))

AC_ARG_WITH([app-branding-suffix],
              AS_HELP_STRING([--with-app-branding-suffix=<suffix>],
                             [A suffix that branded assets will use. Defaults to empty if --with-app-branding is not supplied,
                              otherwise "_brand"]))

AC_ARG_ENABLE([qtapp],
              AS_HELP_STRING([--enable-qtapp],
                             [Also build the qt "app" that is supposed to work similarly to the iOS app,
                              from the JavaScript and the pseudo WebSocket message plumbing point of view.
                              The server is built from the same tree unless --disable-server is given
                              as well. See qt/README.]))

AC_ARG_ENABLE([server],
              AS_HELP_STRING([--disable-server],
                             [Do not build or install coolwsd, its tools, configuration and data files.
                              Only meaningful together with --enable-qtapp: packaging builds of the qt
                              app (Flatpak, Snap, FreeBSD port) use it so that no server ends up in the
                              app package. The server is built by default.]))

AC_ARG_ENABLE([qtapp-tests],
              AS_HELP_STRING([--enable-qtapp-tests],
                             [Enable the WebdriverIO test suite for the Qt app.
                              Requires --enable-qtapp and --with-atspi-driver-path.]))

AC_ARG_WITH([atspi-driver-path],
            AS_HELP_STRING([--with-atspi-driver-path=/path/to/selenium-webdriver-at-spi.py],
                           [Path to the selenium-webdriver-at-spi.py script
                            required to run the Qt app tests.]))

AC_ARG_ENABLE(fuzzers,
    AS_HELP_STRING([--enable-fuzzers@<:@=ENGINE@:>@],
        [Build fuzzer targets. ENGINE is 'libfuzzer' (default) or 'afl'.
         Useful in a separate build tree since it disables coolwsd.
         For best results: --with-sanitizer=address,undefined])
)

AC_ARG_ENABLE(lto,
    AS_HELP_STRING([--disable-lto],
        [Do not use link-time optimization for the fuzzer build. LTO is on by
         default under --enable-fuzzers; disabling it gives much faster
         incremental link times at the cost of fuzzing performance.])
)

AC_ARG_ENABLE([androidapp],
              AS_HELP_STRING([--enable-androidapp],
                             [Use in a tree where the only purpose is to build the Android app that is supposed
                              to work similarly to the iOS app, from the JavaScript and the pseudo WebSocket
                              message plumbing point of view.]))

AC_ARG_ENABLE([android-google-play],
              AS_HELP_STRING([--enable-android-google-play],
                             [When enabled, the app encourages the user periodically to rate the app on Google Play Store.]))

AC_ARG_WITH(android-package-versioncode,
            AS_HELP_STRING([--with-android-package-versioncode=6.7.8-23],
                           [Set the versionCode for the Android package.]),
,)

AC_ARG_WITH(build-id,
            AS_HELP_STRING([--with-build-id=23],
                           [Set the build ID, which will appear after the version with a dash (e.g. 26.04.0.0-23)]))

AC_ARG_WITH(android-abi,
            AS_HELP_STRING([--with-android-abi=x86_64],
                           [Allows specification of a concrete ABI that is to be built for, defaults to the ABI
                            the engine build in --with-lo-builddir was configured for (when only one build dir is
                            provided) or to all 4 supported ABIs at the same time (when there are more builddirs
                            provided in --with-lo-builddir, separated by colons).  The supported ABIs are:
                            armeabi-v7a, arm64-v8a, x86 and x86_64.
                            Please note that you need to specify the build dirs for --with-lo-builddir
                            in the order of armeabi-v7a:arm64-v8a:x86:x86_64 (POCO is taken from each
                            engine build dir's workdir).
                            For example, when you use --with-android-abi="x86_64 x86",
                            you have to specify --with-lo-builddir=::/path/to/x86/builddir:/path/to/x86-64/builddir.
                            If you are building for only a single ABI you may omit the colons.]),
,)

AC_ARG_WITH(app-package-name,
            AS_HELP_STRING([--with-app-package-name="org.collabora.app"],
                           [Set the app package name of the build (the application id of the Android app, or the bundle identifier of the iOS or macOS app).]),
,)

AC_ARG_WITH([app-name],
              AS_HELP_STRING([--with-app-name=<name>],
                             [Set the user-visible name of the app you build. Defaults to "Collabora Office Development Edition".]))

AC_ARG_WITH([user-id],
              AS_HELP_STRING([--with-user-id=cool],
                             [Set the account name of the user required to run the app (outside debug mode).]))

AC_ARG_WITH([icon-theme],
              AS_HELP_STRING([--with-icon-theme=<path>],
                             [Path to custom icon theme (similar to browser/images).]))

AC_ARG_WITH(vendor,
    AS_HELP_STRING([--with-vendor="John the Builder"],
        [Set vendor of the build.]),
,)

AC_ARG_WITH(info-url,
    AS_HELP_STRING([--with-info-url="https://john-the-builder.org"],
        [Set the info url of the build.]),
,)

AC_ARG_WITH(welcome-url,
    AS_HELP_STRING([--with-welcome-url=<url>],
        [Set the welcome url of the build.]),
,)

AC_ARG_ENABLE([seccomp],
              AS_HELP_STRING([--disable-seccomp],
                             [Disable use of linux/seccomp.h header when kernel on target system does not support it.
                              Beware of the security consequences!]))

AC_ARG_ENABLE([landlock],
              AS_HELP_STRING([--disable-landlock],
                             [Disable use of linux/landlock.h header when the build host does not provide it.
                              Beware of the security consequences!]))
AC_ARG_WITH([lokit-path],
            AS_HELP_STRING([--with-lokit-path=<path>],
                           [Path to the "include" directory with the COKit headers.
                            Overrides the value derived from --with-lo-builddir.]))

AC_ARG_WITH([lo-path],
            AS_HELP_STRING([--with-lo-path=<path>],
                           [For Collabora Office for Web, the path to a working installation
                           directory or instdir of Collabora Office, to be used at run-time.
                           Overrides the value derived from --with-lo-builddir.

                           For CODA-W, a *Windows* format path to the core build instdir, used at build-time.
                           All other configure script arguments that are paths are Unix (Git Bash/MSYS2
                           or WSL) paths.]))

AC_ARG_WITH([lo-sourcedir],
            AS_HELP_STRING([--with-lo-sourcedir=<path>],
                           [Mandatory, and relevant, only for a Wasm build.
                            Path to a CollaboraOffice core source tree.]))

AC_ARG_WITH([lo-builddir],
            AS_HELP_STRING([--with-lo-builddir=<path>],
                           [Path to the CollaboraOffice (engine) build tree.
                            For desktop/server builds, sets --with-lokit-path
                            (to <path>/include) and --with-lo-path (to <path>/instdir, or
                            for the macOS app to the app bundle inside it) unless those
                            are given explicitly.
                            For mobile/CODA builds, this is the path to the build directory of
                            the CollaboraOffice core source tree you want to use.
                            In case of macOS, you MUST manually edit the ios/Mobile.xcodeproj/project.pbxproj
                            file and change the references to "../ios-device" to refer to the corresponding
                            CollaboraOffice core source directory (which typically would be the same as the build
                            directory you specify with this option).

                            For Android, if building for multiple ABIs, you should specify multiple trees in the
                            format --with-lo-builddir=/path/to/armeabi-v7a/builddir:/path/to/arm64-v8a/builddir:/path/to/x86/builddir:/path/to/x86_64/builddir.
                            You may omit any ABIs you are not building for, except for armeabi-v7a which must
                            always be provided.

                            If you are building Android for a single ABI only, you may optionally specify only
                            the core for your ABI without any colons. In this case, providing an armeabi-v7a core
                            is not a requirement.]))

AC_ARG_WITH([node-modules-dir],
            [AS_HELP_STRING([--with-node-modules-dir=DIR],
                           [Build the browser node_modules tree under DIR instead of in the
                            browser build directory, and symlink it into the build directory.
                            Put DIR on fast local storage when the build tree sits on a slow
                            filesystem, such as a WSL drvfs mount, where node_modules is slow
                            to create and to read. The tree is still removed and reinstalled on
                            every build. DIR must be an absolute path and is the parent: the
                            tree is created as DIR/node_modules. Default: node_modules is built
                            in the browser build directory.])],
            [NODE_MODULES_DIR="$withval"], [NODE_MODULES_DIR=])
AC_SUBST([NODE_MODULES_DIR])

AC_ARG_WITH([logfile],
            AS_HELP_STRING([--with-logfile=<path>],
                           [Path to the location of the logfile.]))

AC_ARG_WITH([trace-event-file],
            AS_HELP_STRING([--with-trace-event-file=<path>],
                           [Path to the location of the Trace Event file.]))

AC_ARG_WITH([poco-includes],
            AS_HELP_STRING([--with-poco-includes=<path>],
                           [Obsolete and ignored. POCO is now built as one of the engine's
                            third-party libraries and is picked up from the engine's workdir
                            automatically.]),
            [AC_MSG_WARN([--with-poco-includes is obsolete and ignored; POCO is now built in the engine and taken from its workdir.])])

AC_ARG_WITH([zstd-libs],
            AS_HELP_STRING([--with-zstd-libs=<path>],
                           [Obsolete and ignored. zstd is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-zstd-libs is obsolete and ignored; zstd is taken from the engine or the system.])])

AC_ARG_WITH([zstd-includes],
            AS_HELP_STRING([--with-zstd-includes=<path>],
                           [Obsolete and ignored. zstd is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-zstd-includes is obsolete and ignored; zstd is taken from the engine or the system.])])

AC_ARG_WITH([poco-libs],
            AS_HELP_STRING([--with-poco-libs=<path>],
                           [Obsolete and ignored. POCO is now built as one of the engine's
                            third-party libraries and is picked up from the engine's workdir
                            automatically.]),
            [AC_MSG_WARN([--with-poco-libs is obsolete and ignored; POCO is now built in the engine and taken from its workdir.])])

AC_ARG_WITH([libpng-includes],
            AS_HELP_STRING([--with-libpng-includes=<path>],
                           [Obsolete and ignored. libpng is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-libpng-includes is obsolete and ignored; libpng is taken from the engine or the system.])])

AC_ARG_WITH([libpng-libs],
            AS_HELP_STRING([--with-libpng-libs=<path>],
                           [Obsolete and ignored. libpng is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-libpng-libs is obsolete and ignored; libpng is taken from the engine or the system.])])

AC_ARG_WITH([cppunit-includes],
            AS_HELP_STRING([--with-cppunit-includes=<path>],
                           [Obsolete and ignored. Cppunit is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-cppunit-includes is obsolete and ignored; Cppunit is taken from the engine or the system.])])

AC_ARG_WITH([cppunit-libs],
            AS_HELP_STRING([--with-cppunit-libs=<path>],
                           [Obsolete and ignored. Cppunit is taken from the engine when the
                            engine bundles it, otherwise from the system, like the other
                            engine third-party libraries.]),
            [AC_MSG_WARN([--with-cppunit-libs is obsolete and ignored; Cppunit is taken from the engine or the system.])])

AC_ARG_ENABLE([ssl],
            AS_HELP_STRING([--disable-ssl],
                           [Compile without SSL support]))

AC_ARG_WITH([support-public-key],
            AS_HELP_STRING([--with-support-public-key=<public-key-name.pub>],
                [Implements signed key with expiration required for support. Targeted at Collabora Office Service Providers.]))

AC_ARG_WITH([max-connections],
            AS_HELP_STRING([--with-max-connections],
                           [Set the limit on the total number of client connections. Def: 20, Min: 3.]))

AC_ARG_WITH([max-documents],
             AS_HELP_STRING([--with-max-documents],
                           [Set the limit on the total number of documents. Def: 10, Min: 2.]))

AC_ARG_WITH([feedback-url],
            AS_HELP_STRING([--with-feedback-url=<url>],
                           [User feedback URL.]))

AC_ARG_WITH([accessibility-statement-url],
            AS_HELP_STRING([--with-accessibility-statement-url=<url>],
                           [Accessibility statement URL.]))

AC_ARG_WITH([infobar-url],
            AS_HELP_STRING([--with-infobar-url=<url>],
                           [Infobar URL.]))

AC_ARG_WITH([coverage],
             AS_HELP_STRING([--with-coverage=<gcov>],
                            [Enable a code-coverage method. Currently only gcov is supported (works with both gcc and clang).
                            Output HTML in gcov/ directory.
                            Generate report with 'make coverage-report'. Clean coverage files with 'make coverage-clean']))

AC_ARG_WITH([sanitizer],
             AS_HELP_STRING([--with-sanitizer],
                           [Enable one or more compatible sanitizers. E.g. --with-sanitizer=address,undefined,leak]))

AC_ARG_ENABLE([logging-test-asserts],
                AS_HELP_STRING([--enable-logging-test-asserts],
                            [Enable logging of passing test assertions.]))

AC_ARG_WITH([compiler-plugins],
            AS_HELP_STRING([--with-compiler-plugins=<path>],
                [Experimental! Unlikely to work for anyone except Noel! Enable compiler plugins that will perform additional checks during
                 building.]))

AC_ARG_ENABLE(coplugin,
    AS_HELP_STRING([--enable-coplugin],
        [Enables building of a clang plugin that performs COOL-specific checks.])
)

AC_ARG_ENABLE([werror],
            AS_HELP_STRING([--disable-werror],
                          [Do not turn warnings into errors.]))

AC_ARG_ENABLE([cypress],
            AS_HELP_STRING([--enable-cypress],
                           [Enable cypress tests.]))

AC_ARG_ENABLE([tests],
            AS_HELP_STRING([--disable-tests],
                           [Do not build and run unit tests.]))

AC_ARG_WITH([load-limit],
            AS_HELP_STRING([--with-load-limit=N],
                           [Pass -l N to make, so that no new job starts while the system load average is at or above N. Defaults to the number of processors. Pass --without-load-limit to build without any load limit.]))

AC_ARG_WITH([help-url],
            AS_HELP_STRING([--with-help-url=<url>],
                [Set the base URL of the online help. By default help is disabled: the Help buttons of dialogs are hidden and no external help website is used. Pass e.g. --with-help-url=https://help.collaboraoffice.com/help.html? to enable it.]),,)

AC_ARG_WITH([dictionaries],
            AS_HELP_STRING([--with-dictionaries=<language list>],
                [List of supported languages of Writing Aids (spell checker, grammar checker, thesaurus, hyphenation)
                 on this instance. Allowing too many has negative effect on startup performance. Default: de_DE en_GB
                 en_US es_ES fr_FR it nl pt_BR pt_PT ru.]))

AC_ARG_ENABLE([feature-lock],
              AS_HELP_STRING([--enable-feature-lock],
                             [Enable control over which uno-commands/feature to lock.]))

AC_ARG_ENABLE([feature-restriction],
              AS_HELP_STRING([--enable-feature-restriction],
                             [Enable control over which uno-commands/feature to disable completely.]))

AC_ARG_ENABLE([experimental],
              AS_HELP_STRING([--enable-experimental],
                             [Enable experimental features and behavior]))

# POCO is now built as a static library in the engine, with undecorated names
# (libPocoFoundation.a etc.), so there is never a debug 'd' suffix.
POCO_DEBUG_SUFFIX=
POCODEBUG=
POCO_LIBS=
POCO_LIBS_WHOLE=
POCO_LIBS_HOST=

ENABLE_DEBUG=false
ENABLE_DEBUG_PROTOCOL=false
ENABLE_BUNDLE=true
COOLWSD_LOGLEVEL="warning"
COOLWSD_LOG_TO_FILE="false"
COOLWSD_LOGFILE="/var/log/coolwsd.log"
COOLWSD_TRACEEVENTFILE="/var/log/coolwsd.trace.json"
COOLWSD_ANONYMIZE_USER_DATA=false
COOLWSD_LOG_UICMD_TO_FILE="false"
COOLWSD_LOGFILE_UICMD="/var/log/coolwsd-ui-cmd.log"
BROWSER_LOGGING="false"
debug_msg="secure mode: product build"
anonym_msg=""
ENABLE_EXPERIMENTAL=false
experimental_msg="disabled by default"
bundle_msg="using uglified bundled JS and CSS"
LOK_LOG_ASSERTIONS=0
log_asserts_msg="disabled"
SSL_VERIFY="true"
SERVER_SIGNATURE="false"

# a reasonable default
NUM_PRESPAWN_CHILDREN=4

AC_MSG_CHECKING([whether to enable a developer build])
if test "$enable_developer" = "yes"; then
    AC_MSG_RESULT([yes])
    dnl Set the defaults only when the matching option was not given, so an
    dnl explicit --disable-debug / --disable-cypress still wins.
    test -z "$enable_debug"   && enable_debug=yes
    test -z "$enable_cypress" && enable_cypress=yes
    dnl Prepend the debug compiler flags so a user-supplied optimization level
    dnl (for example CXXFLAGS=-O2) appears later and overrides the -O0. Level 3
    dnl debug info records macro definitions so they can be expanded in gdb.
    CFLAGS="-O0 -ggdb3 $CFLAGS"
    CXXFLAGS="-O0 -ggdb3 $CXXFLAGS"
else
    AC_MSG_RESULT([no])
fi

AC_MSG_CHECKING([whether to enable debug build])
if test "$enable_debug" = "yes"; then
   AC_MSG_RESULT([yes])
   AC_DEFINE([ENABLE_DEBUG],1,[Whether to compile in some extra debugging support code and disable some security pieces])
   AC_DEFINE([CONFIG_STATIC_TYPE],,[Static config values are disabled in debug builds to allow for overriding in tests])
   ENABLE_DEBUG=true
   ENABLE_DEBUG_0_OR_1=1
   ENABLE_DEBUG_PROTOCOL=true
   COOLWSD_LOGLEVEL="trace"
   COOLWSD_LOG_TO_FILE="true"
   COOLWSD_LOGFILE="/tmp/coolwsd.log"
   COOLWSD_TRACEEVENTFILE="/tmp/coolwsd.trace.json"
   COOLWSD_ANONYMIZE_USER_DATA=false
   COOLWSD_LOG_UICMD_TO_FILE="true"
   COOLWSD_LOGFILE_UICMD="/tmp/coolwsd-ui-cmd.log"
   BROWSER_LOGGING="true"
   debug_msg="low security debugging mode"
   SSL_VERIFY="false"
   SERVER_SIGNATURE="true"

   # helps attaching to the right process
   NUM_PRESPAWN_CHILDREN=1

   AC_MSG_CHECKING([whether to bundle JS and CSS files])
   if test "$enable_bundle" != "yes"; then
      ENABLE_BUNDLE=false
      bundle_msg="using individual JS and CSS files"
      AC_MSG_RESULT([no ($bundle_msg)])
   else
      AC_MSG_RESULT([yes])
   fi

   AC_MSG_CHECKING([whether to enable log passing test assertions in debug build (default)])
   if test "$enable_logging_test_asserts" != "no"; then
      LOK_LOG_ASSERTIONS=1
      log_asserts_msg="enabled"
      AC_MSG_RESULT([yes (override with --disable-logging-test-asserts)])
    else
      AC_MSG_RESULT([no (to enable --enable-logging-test-asserts)])
    fi
else
    ENABLE_DEBUG_0_OR_1=0
    AC_MSG_RESULT([no (Release build)])
    AC_DEFINE([ENABLE_DEBUG],0,[Whether to compile in some extra debugging support code and disable some security pieces])
    AC_DEFINE([CONFIG_STATIC_TYPE],static,[Static config values are enabled in release builds for performance])
fi
AC_SUBST(ENABLE_DEBUG)
AC_SUBST(ENABLE_DEBUG_0_OR_1)

dnl Pick a fast linker (lld/mold/gold) for debug builds; the system
dnl default ld is commonly the slow GNU bfd.
AC_ARG_ENABLE(ld,
    AS_HELP_STRING([--enable-ld=<linker>],
        [Use the given linker (lld, mold or gold), optionally as <linker>:<path>
         to also set --ld-path (clang only). With no argument, or =yes, pick the
         fastest available linker. With no --enable-ld at all a debug build still
         auto-picks; --disable-ld forces the system default linker.]),
,)

check_use_ld()
{
    use_ld="-fuse-ld=${1%%:*}"
    use_ld_path="${1#*:}"
    if test "$use_ld_path" != "$1"; then
        if test "$cxx_clang" = "true"; then
            use_ld="${use_ld} --ld-path=${use_ld_path}"
        else
            dnl libtool strips the gcc -B<path> option, so naming a linker by
            dnl path only works with clang.
            AC_MSG_ERROR([a linker path is only supported with clang])
        fi
    fi
    use_ld_fail_if_error=$2
    AC_MSG_CHECKING([whether $CXX links with $use_ld])
    use_ld_ldflags_save="$LDFLAGS"
    LDFLAGS="$LDFLAGS $use_ld"
    use_ld_ok=
    AC_LANG_PUSH([C++])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([], [])], [use_ld_ok=yes], [])
    AC_LANG_POP([C++])
    if test -n "$use_ld_ok"; then
        AC_MSG_RESULT([yes])
        return 0
    fi
    AC_MSG_RESULT([no])
    if test -n "$use_ld_fail_if_error"; then
        AC_MSG_ERROR([the requested linker '$1' does not work])
    fi
    LDFLAGS="$use_ld_ldflags_save"
    return 1
}

if test "$enable_ld" != "no"; then
    if test "$GXX" = "yes" -a "$host_os" != "emscripten"; then
        if test -n "$enable_ld" -a "$enable_ld" != "yes"; then
            dnl an explicit --enable-ld=<linker> must work
            check_use_ld "$enable_ld" fail_if_error
        elif test "$ENABLE_DEBUG" = "true" -o "$enable_ld" = "yes"; then
            dnl gold is deprecated, try it last before the slow default ld
            check_use_ld lld || check_use_ld mold || check_use_ld gold || true
        fi
        dnl report which linker the compiler actually drives, and nudge
        dnl debug builds off the slow default GNU ld.
        ld_output=$(echo 'int main() { return 0; }' | $CC -Wl,-v -x c -o conftest.out - $CFLAGS $LDFLAGS 2>/dev/null)
        rm -f conftest.out
        ld_used=$(echo "$ld_output" | grep -E '(^GNU gold|^GNU ld|^LLD|^mold)')
        if test -z "$ld_used"; then
            ld_used="unknown"
        fi
        AC_MSG_CHECKING([for linker that is used])
        AC_MSG_RESULT([$ld_used])
        if test "$ENABLE_DEBUG" = "true"; then
            if echo "$ld_used" | grep -q "^GNU ld"; then
                AC_MSG_WARN([The default GNU linker is slow, consider using lld or mold.])
            fi
        fi
    else
        if test "$enable_ld" = "yes"; then
            AC_MSG_ERROR([--enable-ld not supported])
        fi
    fi
fi

AC_SUBST(ENABLE_BUNDLE)
AC_SUBST(COOLWSD_LOGLEVEL)
AC_DEFINE_UNQUOTED([COOLWSD_LOGLEVEL],["$COOLWSD_LOGLEVEL"],[Default coolwsd loglevel.])
AC_SUBST(COOLWSD_LOG_TO_FILE)
AC_SUBST(COOLWSD_LOG_UICMD_TO_FILE)
AC_SUBST(BROWSER_LOGGING)
AC_SUBST(NUM_PRESPAWN_CHILDREN)
AC_DEFINE_UNQUOTED([NUM_PRESPAWN_CHILDREN],["$NUM_PRESPAWN_CHILDREN"],[Default number of pre-spawn children.])

DEBUG_ABSSRCDIR=`(cd "$srcdir" && pwd -P)`
AC_DEFINE_UNQUOTED([DEBUG_ABSSRCDIR], ["$DEBUG_ABSSRCDIR"], [Absolute path to the top-level source directory])

if test "$enable_debug_protocol" = no; then
   ENABLE_DEBUG_PROTOCOL=false
fi
AC_SUBST(ENABLE_DEBUG_PROTOCOL)

ENABLE_BROWSERSYNC=
browsersync_msg="disabled: copy files to the target directory"
if test "$enable_browsersync" = "yes"; then
   ENABLE_BROWSERSYNC=true
   browsersync_msg="enabled: create symlinks in the target directory"
fi
AC_SUBST(ENABLE_BROWSERSYNC)

if test -n "$with_logfile" ; then
   COOLWSD_LOGFILE="$with_logfile"
fi
AC_SUBST(COOLWSD_LOGFILE)
AC_DEFINE_UNQUOTED([COOLWSD_LOGFILE],["$COOLWSD_LOGFILE"],[Default location of coolwsd log file])
AC_SUBST(COOLWSD_LOGFILE_UICMD)
AC_DEFINE_UNQUOTED([COOLWSD_LOGFILE_UICMD],["$COOLWSD_LOGFILE_UICMD"],[Default location of coolwsd UI command log file])

if test -n "$with_trace_event_file" ; then
   COOLWSD_TRACEEVENTFILE="$with_trace_event_file"
fi
AC_SUBST(COOLWSD_TRACEEVENTFILE)
AC_DEFINE_UNQUOTED([COOLWSD_TRACEEVENTFILE], [["]$COOLWSD_TRACEEVENTFILE["]], [Destination for Trace Event output])

if test "$enable_anonymization" = "yes" ; then
   COOLWSD_ANONYMIZE_USER_DATA=true
   anonym_msg="anonymization of user-data is enabled"
fi
AC_DEFINE_UNQUOTED([COOLWSD_ANONYMIZE_USER_DATA],[$COOLWSD_ANONYMIZE_USER_DATA],[Enable permanent anonymization in logs])
AC_SUBST(COOLWSD_ANONYMIZE_USER_DATA)

if test "$enable_logging_test_asserts" = "yes" ; then
   LOK_LOG_ASSERTIONS=1
   log_asserts_msg="enabled"
fi
AC_DEFINE_UNQUOTED([LOK_LOG_ASSERTIONS],[$LOK_LOG_ASSERTIONS],[Enable logging of test assertions])
AC_SUBST(LOK_LOG_ASSERTIONS)

if test -z "$anonym_msg";  then
  anonym_msg="anonymization of user-data is disabled"
fi

if test "$enable_experimental" = "yes" ; then
  ENABLE_EXPERIMENTAL=true
  experimental_msg="enabled by default"
  SSL_VERIFY="false"
fi
AC_SUBST(ENABLE_EXPERIMENTAL)
AC_DEFINE_UNQUOTED([ENABLE_EXPERIMENTAL_DEFAULT],["$ENABLE_EXPERIMENTAL"],[Default of experimental_features.])

AC_MSG_CHECKING([if ssl verification is enabled by default])
AC_MSG_RESULT([$SSL_VERIFY])
AC_DEFINE_UNQUOTED([SSL_VERIFY],["$SSL_VERIFY"],[Default SSL Verification mode])
AC_SUBST(SSL_VERIFY)

AC_SUBST(SERVER_SIGNATURE)

dnl check for a file at a path with an env-var with a given suffix
AC_DEFUN([CHK_FILE_VAR], dnl $1:env-var, $2:filename-to-match, $3:cleartext-name, $4:suffix, $5:env-var to define if found
[
   if test -n "$[$1][$4]" -o "z[$4]" = "z"; then
       found_file=""
       for f in $2; do
           if test -f "$[$1][$4]/$f"; then
               found_file="$f"
               ifelse([$5], [], [], [AS_VAR_SET([$5], [$f])])
               break
           fi
       done
       if test -n "$found_file"; then
           AC_MSG_RESULT([$[$1][$4]])
       else
           AC_MSG_ERROR([This is not a [$3] [$4] directory, none of ($2) found in $[$1][$4]])
       fi
   fi
]) dnl CHK_FILE_VAR

# macOS: When configuring for building the app itself, on macOS, we need these.
# But not when just configuring for building the JS on Linux, for copying over
# to the Mac.
# Android: We need these to setup the CMakeLists.txt properly.
LOSOURCEDIR=
LOBUILDDIR=
ANDROID_ABI="armeabi-v7a"
ANDROID_ABI_SPLIT="'armeabi-v7a'"
LOBUILDDIR_ARM64_V8A=
LOBUILDDIR_X86=
LOBUILDDIR_X86_64=
POCOINCLUDE=
POCOINCLUDE_ARM64_V8A=
POCOINCLUDE_X86=
POCOINCLUDE_X86_64=
POCOLIB=
POCOLIB_ARM64_V8A=
POCOLIB_X86=
POCOLIB_X86_64=
POCODEBUG=

ZSTDINCLUDE=
ZSTDINCLUDE_ARM64_V8A=
ZSTDINCLUDE_X86=
ZSTDINCLUDE_X86_64=
ZSTDLIB=
ZSTDLIB_ARM64_V8A=
ZSTDLIB_X86=
ZSTDLIB_X86_64=

if test \( "$enable_iosapp" = "yes" -a `uname -s` = "Darwin" \) -o \( "$enable_windowsapp" = "yes" \) -o \( "$enable_androidapp" = "yes" \) -o "$host_os" = "emscripten" ; then
   if test "$host_os" = emscripten; then
      AC_MSG_CHECKING([for CollaboraOffice source tree to build against])
      if test -z "$with_lo_sourcedir"; then
         AC_MSG_ERROR([You MUST use the --with-lo-sourcedir option when configuring a Wasm build.])
      fi
      LOSOURCEDIR=$(readlink -f "$with_lo_sourcedir")
   fi

   AC_MSG_CHECKING([for CollaboraOffice build tree to build against])
   if test -z "$with_lo_builddir"; then
      if test "$enable_androidapp" = "yes" -o "$enable_iosapp" = "yes"; then
         # The Android and iOS engines are built in the monorepo's engine/ directory, like the
         # Linux and macOS ones, so that is the default when no other build directory is named.
         with_lo_builddir="engine"
      else
         AC_MSG_ERROR([You MUST use the --with-lo-builddir option when configuring the Windows app or the Wasm build tree.])
      fi
   fi

   LOBUILDDIR="$with_lo_builddir"
   if test "$enable_androidapp" = "yes" ; then
      if echo "$LOBUILDDIR" | grep -qs ':' ; then
         LOBUILDDIR=`echo $with_lo_builddir | cut -d: -f1`
         LOBUILDDIR_ARM64_V8A=`echo $with_lo_builddir | cut -d: -f2`
         LOBUILDDIR_X86=`echo $with_lo_builddir | cut -d: -f3`
         LOBUILDDIR_X86_64=`echo $with_lo_builddir | cut -d: -f4`
      fi

      if test -z "$LOBUILDDIR_ARM64_V8A" ; then
         LOBUILDDIR_ARM64_V8A="$LOBUILDDIR"
      fi
      if test -z "$LOBUILDDIR_X86" ; then
         LOBUILDDIR_X86="$LOBUILDDIR"
      fi
      if test -z "$LOBUILDDIR_X86_64" ; then
         LOBUILDDIR_X86_64="$LOBUILDDIR"
      fi

      LOBUILDDIR_ARM64_V8A=`readlink -f "$LOBUILDDIR_ARM64_V8A"`
      LOBUILDDIR_X86=`readlink -f "$LOBUILDDIR_X86"`
      LOBUILDDIR_X86_64=`readlink -f "$LOBUILDDIR_X86_64"`
   fi

   LOBUILDDIR=`readlink -f "$LOBUILDDIR"`

   # Use the setuprc or setup.ini file existence as a sanity check.
   if test "$enable_windowsapp" = "yes"; then
      setuprc=setup.ini
   else
      setuprc=setuprc
   fi

   if test -f "$LOBUILDDIR/instdir/program/$setuprc"; then
      AC_MSG_RESULT([$LOBUILDDIR])
   else
      AC_MSG_ERROR([This is not a CollaboraOffice core build directory: $LOBUILDDIR])
   fi

   if test "$enable_androidapp" = "yes" ; then
      AC_MSG_CHECKING([for Android ABI to build for])
      if test -n "$with_android_abi" ; then
         ANDROID_ABI=`echo $with_android_abi | sed 's/:/ /g'`
      elif echo "$with_lo_builddir" | grep -qs ':' ; then
         ANDROID_ABI="armeabi-v7a arm64-v8a x86 x86_64"
      elif test -f "$LOBUILDDIR/config_host.mk" ; then
         # A single engine build is for one ABI, and its config_host.mk records which one.
         ANDROID_ABI=`sed -n 's/^export ANDROID_APP_ABI=//p' "$LOBUILDDIR/config_host.mk"`
         if test -z "$ANDROID_ABI" ; then
            AC_MSG_ERROR([The engine build in $LOBUILDDIR is not configured for Android.])
         fi
      fi
      ANDROID_ABI_SPLIT=`echo $ANDROID_ABI | sed "s/^/'/g;s/ /','/g;s/$/'/g"`
      AC_MSG_RESULT([$ANDROID_ABI])
   fi

   if test -n "$LOBUILDDIR_ARM64_V8A" ; then
      if test -f "$LOBUILDDIR_ARM64_V8A/workdir/LinkTarget/StaticLibrary/liblibpng.a" ; then
         AC_MSG_RESULT([$LOBUILDDIR_ARM64_V8A])
      else
         AC_MSG_ERROR([This is not a CollaboraOffice ARM64 core build directory: $LOBUILDDIR_ARM64_V8A])
      fi
   fi

   if test -n "$LOBUILDDIR_X86" ; then
      if test -f "$LOBUILDDIR_X86/workdir/LinkTarget/StaticLibrary/liblibpng.a" ; then
         AC_MSG_RESULT([$LOBUILDDIR_X86])
      else
         AC_MSG_ERROR([This is not a CollaboraOffice x86 core build directory: $LOBUILDDIR_X86])
      fi
   fi

   if test -n "$LOBUILDDIR_X86_64" ; then
      if test -f "$LOBUILDDIR_X86_64/workdir/LinkTarget/StaticLibrary/liblibpng.a" ; then
         AC_MSG_RESULT([$LOBUILDDIR_X86_64])
      else
         AC_MSG_ERROR([This is not a CollaboraOffice x86-64 core build directory: $LOBUILDDIR_X86_64])
      fi
   fi

   if test "$enable_windowsapp" = "yes" ; then
      LOBUILDDIR_WINDOWS=`UnixDirToWindows "$LOBUILDDIR"`

      # $LOBUILDDIR/include may be a symlink (left by an out-of-tree engine
      # build) that native msbuild/clang-cl cannot follow; UnixDirToWindows
      # resolves it into the real target.
      LOINCLUDE_WINDOWS=`UnixDirToWindows "$LOBUILDDIR/include"`

      # The Windows app's C++ projects build with the clang-cl (ClangCL)
      # platform toolset. Confirm Visual Studio has both the Clang compiler
      # and the clang-cl MSBuild toolset up front, otherwise the msbuild step
      # later fails with a cryptic "error MSB8020: The build tools for ClangCL
      # (Platform Toolset = 'ClangCL') cannot be found". vswhere lives at a
      # fixed location regardless of where VS itself is installed.
      AC_MSG_CHECKING([for the Visual Studio clang-cl (ClangCL) toolset])
      # Resolve vswhere to a Unix path and run the .exe directly: going through
      # cmd.exe mangles the quotes the spaced path needs, so it would not run.
      if command -v cygpath >/dev/null 2>&1; then
         # printenv avoids cmd.exe, whose /c switch the MSYS argument
         # conversion would rewrite into a path - but the parenthesized
         # variable name does not always survive into an MSYS2 shell, so
         # fall back to the well-known default location.
         VSWHERE_DIR=`printenv 'ProgramFiles(x86)' 2>/dev/null`
         if test -z "$VSWHERE_DIR"; then
            VSWHERE_DIR="C:\\Program Files (x86)"
         fi
         VSWHERE=`cygpath -u "$VSWHERE_DIR" 2>/dev/null`/"Microsoft Visual Studio/Installer/vswhere.exe"
      else
         VSWHERE_DIR=`cmd.exe /c 'echo %ProgramFiles(x86)%' 2>/dev/null | tr -d '\r'`
         VSWHERE=`wslpath -u "$VSWHERE_DIR" 2>/dev/null`/"Microsoft Visual Studio/Installer/vswhere.exe"
      fi
      CLANGCL_VS=`"$VSWHERE" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset -property installationPath 2>/dev/null | tr -d '\r'`
      if test -n "$CLANGCL_VS"; then
         AC_MSG_RESULT([$CLANGCL_VS])
      else
         AC_MSG_ERROR([the clang-cl toolset was not found in any Visual Studio installation. The Windows app builds with PlatformToolset=ClangCL, so msbuild would fail with MSB8020. Install both "C++ Clang Compiler for Windows" (Microsoft.VisualStudio.Component.VC.Llvm.Clang) and "MSBuild support for LLVM (clang-cl) toolset" (Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset), for example by applying windows/.config/2026.vsconfig through the Visual Studio Installer.])
      fi
   fi
fi

dnl Match the standard-library debug mode of the engine build whose static libraries online links
dnl against.  This manually mirrors the logic in the engine's solenv/gbuild/platform/com_GCC_defs.mk
dnl so the two stay in step.  $1 is the engine build directory the static libraries are taken from.
m4_define([ONLINE_MATCH_ENGINE_STDLIB_ABI],
[AS_IF([test ! -f "$1/config_host.mk"],
       [AC_MSG_ERROR([$1/config_host.mk not found; build the engine first so its standard-library ABI can be matched])])
 engine_enable_dbgutil=`sed -n 's/^export ENABLE_DBGUTIL=//p' "$1/config_host.mk"`
 engine_have_libstdcpp=`sed -n 's/^export HAVE_LIBSTDCPP=//p' "$1/config_host.mk"`
 engine_libcpp_debug=`sed -n 's/^export LIBCPP_DEBUG=//p' "$1/config_host.mk"`
 engine_stdlib_debug=
 AS_IF([test "$engine_enable_dbgutil" = TRUE],
       [AS_IF([test -n "$engine_have_libstdcpp"],
              [engine_stdlib_debug=-D_GLIBCXX_DEBUG],
              [engine_stdlib_debug="$engine_libcpp_debug"])])
 AS_IF([test -n "$engine_stdlib_debug"],
       [AC_MSG_NOTICE([matching engine standard-library debug mode: $engine_stdlib_debug])
        CXXFLAGS="$CXXFLAGS $engine_stdlib_debug"])])

if test \( "$enable_iosapp" = "yes" -a `uname -s` = "Darwin" \) -o \( "$enable_macosapp" = "yes" \) -o \( "$enable_windowsapp" = "yes" \) -o \( "$enable_androidapp" = "yes" \) -o "$host_os" = "emscripten" ; then
   # POCO, zstd and libpng are built as third-party libraries in the engine and
   # picked up from its workdir; engine_builddir is that engine build tree.
   # For iOS, Android, Windows and WASM the engine build tree is $LOBUILDDIR, set
   # further up from --with-lo-builddir (Android has one such tree per ABI).  The
   # option defaults to "engine" for iOS and Android, and the Windows app and WASM
   # have to give it.  The macOS app instead builds the engine in-tree, like the
   # Linux build, so it reads --with-lo-builddir directly (default "engine") and
   # $LOBUILDDIR is left empty for it.
   if test "$enable_macosapp" = "yes"; then
      engine_builddir=`readlink -f "${with_lo_builddir:-engine}"`
   else
      engine_builddir="$LOBUILDDIR"
   fi
   AC_MSG_CHECKING([for Poco built in the engine])
   POCOINCLUDE="$engine_builddir/workdir/UnpackedTarball/poco/include"
   POCOLIB="$engine_builddir/workdir/LinkTarget/StaticLibrary"
   if test "$enable_androidapp" = "yes" ; then
      POCOINCLUDE_ARM64_V8A="$LOBUILDDIR_ARM64_V8A/workdir/UnpackedTarball/poco/include"
      POCOINCLUDE_X86="$LOBUILDDIR_X86/workdir/UnpackedTarball/poco/include"
      POCOINCLUDE_X86_64="$LOBUILDDIR_X86_64/workdir/UnpackedTarball/poco/include"
      POCOLIB_ARM64_V8A="$LOBUILDDIR_ARM64_V8A/workdir/LinkTarget/StaticLibrary"
      POCOLIB_X86="$LOBUILDDIR_X86/workdir/LinkTarget/StaticLibrary"
      POCOLIB_X86_64="$LOBUILDDIR_X86_64/workdir/LinkTarget/StaticLibrary"
   fi
   AC_MSG_RESULT([$POCOLIB])

   ONLINE_MATCH_ENGINE_STDLIB_ABI([$engine_builddir])

   # Sanity checks
   CHK_FILE_VAR(POCOINCLUDE,Poco/Poco.h,Poco include)
   CHK_FILE_VAR(POCOINCLUDE,Poco/Poco.h,Poco include,_ARM64_V8A)
   CHK_FILE_VAR(POCOINCLUDE,Poco/Poco.h,Poco include,_X86)
   CHK_FILE_VAR(POCOINCLUDE,Poco/Poco.h,Poco include,_X86_64)

   if test "$enable_windowsapp" = "yes" ; then
      POCOINCLUDE_WINDOWS=`UnixDirToWindows "$POCOINCLUDE"`
   fi

   # Sanity checks; the engine builds undecorated static libraries
   # (libPocoFoundation.a, or PocoFoundation.lib with MSVC).
   if test "$enable_windowsapp" = "yes"; then
      CHK_FILE_VAR(POCOLIB,PocoFoundation.lib,Poco lib)
   else
      CHK_FILE_VAR(POCOLIB,libPocoFoundation.a,Poco lib)
      CHK_FILE_VAR(POCOLIB,libPocoFoundation.a,Poco lib,_ARM64_V8A)
      CHK_FILE_VAR(POCOLIB,libPocoFoundation.a,Poco lib,_X86)
      CHK_FILE_VAR(POCOLIB,libPocoFoundation.a,Poco lib,_X86_64)
   fi

   if test "$enable_windowsapp" = "yes" ; then
      POCOLIB_WINDOWS=`UnixDirToWindows "$POCOLIB"`
   fi

   # zstd comes from the engine workdir too.  The Windows app links it via the
   # vcxproj (MSVC zstd.lib), so only the other native app builds need the
   # configure variables here.
   if test "$enable_windowsapp" != "yes"; then
      AC_MSG_CHECKING([for zstd built in the engine])
      ZSTDINCLUDE="$engine_builddir/workdir/UnpackedTarball/zstd/lib"
      ZSTDLIB="$engine_builddir/workdir/LinkTarget/StaticLibrary"
      if test "$enable_androidapp" = "yes" ; then
         ZSTDINCLUDE_ARM64_V8A="$LOBUILDDIR_ARM64_V8A/workdir/UnpackedTarball/zstd/lib"
         ZSTDINCLUDE_X86="$LOBUILDDIR_X86/workdir/UnpackedTarball/zstd/lib"
         ZSTDINCLUDE_X86_64="$LOBUILDDIR_X86_64/workdir/UnpackedTarball/zstd/lib"
         ZSTDLIB_ARM64_V8A="$LOBUILDDIR_ARM64_V8A/workdir/LinkTarget/StaticLibrary"
         ZSTDLIB_X86="$LOBUILDDIR_X86/workdir/LinkTarget/StaticLibrary"
         ZSTDLIB_X86_64="$LOBUILDDIR_X86_64/workdir/LinkTarget/StaticLibrary"
      fi
      AC_MSG_RESULT([$ZSTDLIB])

      # Sanity checks
      CHK_FILE_VAR(ZSTDINCLUDE,zstd.h,Zstd include)
      CHK_FILE_VAR(ZSTDINCLUDE,zstd.h,Zstd include,_ARM64_V8A)
      CHK_FILE_VAR(ZSTDINCLUDE,zstd.h,Zstd include,_X86)
      CHK_FILE_VAR(ZSTDINCLUDE,zstd.h,Zstd include,_X86_64)
      CHK_FILE_VAR(ZSTDLIB,libzstd.a,Zstd lib)
      CHK_FILE_VAR(ZSTDLIB,libzstd.a,Zstd lib,_ARM64_V8A)
      CHK_FILE_VAR(ZSTDLIB,libzstd.a,Zstd lib,_X86)
      CHK_FILE_VAR(ZSTDLIB,libzstd.a,Zstd lib,_X86_64)
   fi
fi

AC_SUBST(LOSOURCEDIR)
AC_SUBST(LOBUILDDIR)
AC_SUBST(LOBUILDDIR_WINDOWS)
AC_SUBST(LOINCLUDE_WINDOWS)
AC_SUBST(ANDROID_ABI)
AC_SUBST(ANDROID_ABI_SPLIT)
AC_SUBST(LOBUILDDIR_ARM64_V8A)
AC_SUBST(LOBUILDDIR_X86)
AC_SUBST(LOBUILDDIR_X86_64)
AC_SUBST(POCOINCLUDE)
AC_SUBST(POCOINCLUDE_ARM64_V8A)
AC_SUBST(POCOINCLUDE_X86)
AC_SUBST(POCOINCLUDE_X86_64)
AC_SUBST(POCOINCLUDE_WINDOWS)
AC_SUBST(POCOLIB)
AC_SUBST(POCOLIB_ARM64_V8A)
AC_SUBST(POCOLIB_X86)
AC_SUBST(POCOLIB_X86_64)
AC_SUBST(POCOLIB_WINDOWS)
AC_SUBST(POCODEBUG)
AC_SUBST(ZSTDINCLUDE)
AC_SUBST(ZSTDINCLUDE_ARM64_V8A)
AC_SUBST(ZSTDINCLUDE_X86)
AC_SUBST(ZSTDINCLUDE_X86_64)
AC_SUBST(ZSTDLIB)
AC_SUBST(ZSTDLIB_ARM64_V8A)
AC_SUBST(ZSTDLIB_X86)
AC_SUBST(ZSTDLIB_X86_64)

# The native app builds take libpng from the engine (like zstd and POCO):
# Windows links it via the vcxproj, and iOS/Android/WASM reference the engine
# workdir directly in their own project files, so only the macOS app needs these
# configure variables (consumed by macos/coda/Config.xcconfig.in).  The Linux
# build leaves them empty and instead sets PNG_CFLAGS/PNG_LIBS further down.
if test "$enable_macosapp" = "yes"; then
   AC_MSG_CHECKING([for libpng built in the engine])
   LIBPNG_INCLUDES="$engine_builddir/workdir/UnpackedTarball/libpng"
   LIBPNG_LIBS="$engine_builddir/workdir/LinkTarget/StaticLibrary"
   # CollaboraOffice builds libpng as liblibpng.a (double "lib" prefix).
   LIBPNG_STATIC_LIB="liblibpng.a"
   AC_MSG_RESULT([$LIBPNG_LIBS])
   CHK_FILE_VAR(LIBPNG_INCLUDES,png.h,png.h include)
   CHK_FILE_VAR(LIBPNG_LIBS,liblibpng.a,libpng lib)
else
   LIBPNG_INCLUDES=
   LIBPNG_LIBS=
   LIBPNG_STATIC_LIB=
fi

AC_SUBST(LIBPNG_INCLUDES)
AC_SUBST(LIBPNG_LIBS)
AC_SUBST(LIBPNG_STATIC_LIB)

if test "$enable_iosapp" != yes -a "$enable_windowsapp" != yes -a "$enable_androidapp" != yes; then
   if test -z "$with_lo_builddir"; then
      with_lo_builddir="engine"
   fi
   if test -z "$with_lokit_path"; then
      with_lokit_path="$with_lo_builddir/include"
   fi
   if test -z "$with_lo_path"; then
      if test "$enable_macosapp" = "yes"; then
         # The macOS engine installs into an app bundle inside instdir, named after the
         # product. The config_host.mk of the engine build records the path of that bundle.
         with_lo_path=`sed -n 's/^export INSTROOTBASE=//p' "$with_lo_builddir/config_host.mk"`
      else
         with_lo_path="$with_lo_builddir/instdir"
      fi
   fi

   LOKIT_PATH=`readlink -f $with_lokit_path`

   # The engine build tree that gbuild builds online's C++ artifacts against.
   # Derived from --with-lo-builddir rather than from --with-lo-path, which in
   # a packaging build is the run-time installation (/opt/collaboraoffice) and
   # has no build tree above it.
   ENGINE_BUILDDIR=`readlink -f "$with_lo_builddir"`
fi

if test "$enable_iosapp" = "yes" -o "$enable_androidapp" = "yes"; then
   if test -n "$LOKIT_PATH" ; then
      AC_MSG_ERROR([--with-lokit-path is ignored on iOS / Android, please remove the parameter.])
      LOKIT_PATH=`readlink -f $LOBUILDDIR/include`
   fi
fi

AC_SUBST(LOKIT_PATH)
AC_SUBST(ENGINE_BUILDDIR)

ENABLE_ANDROIDAPP=
if test "$enable_androidapp" = "yes"; then
    ENABLE_ANDROIDAPP=true
fi
AC_SUBST(ENABLE_ANDROIDAPP)
AM_CONDITIONAL([ENABLE_ANDROIDAPP], [test "$ENABLE_ANDROIDAPP" = "true"])

APP_PACKAGE_NAME=
AC_MSG_CHECKING([for app package name])
if test -z "$with_app_package_name" -o "$with_app_package_name" = "no"; then
    if test "$enable_iosapp" = "yes"; then
        # The bundle identifier of the official Collabora Office iOS app.
        APP_PACKAGE_NAME="com.collabora.office.Mobile"
    else
        APP_PACKAGE_NAME="org.collabora.app"
    fi
    AC_MSG_RESULT([not set, using $APP_PACKAGE_NAME])
else
    APP_PACKAGE_NAME="$with_app_package_name"
    AC_MSG_RESULT([$APP_PACKAGE_NAME])
fi
AC_SUBST(APP_PACKAGE_NAME)

APP_NAME="Collabora Office Development Edition"
if test -n "$with_app_name"; then
   APP_NAME="$with_app_name"
fi
AC_DEFINE_UNQUOTED([APP_NAME],["$APP_NAME"],[The user-visible name of the app you build.])
AC_DEFINE_UNQUOTED([COOLWSD_PRODUCT_NAME],["$APP_NAME"],[The user-visible name of the app])
AC_SUBST(APP_NAME)

VENDOR=
AC_MSG_CHECKING([for vendor])
if test \( "$enable_iosapp" = yes -o "$enable_macosapp" = yes \) -a -z "$with_vendor"; then
    AC_MSG_ERROR([You must use --with-vendor when configuring for the iOS / macOS app])
fi
if test -z "$with_vendor" -o "$with_vendor" = "no"; then
    VENDOR="$USERNAME"

    if test -z "$VENDOR"; then
        VENDOR="$USER"
    fi

    if test -z "$VENDOR"; then
        VENDOR="`id -u -n`"
    fi

    AC_MSG_RESULT([not set, using $VENDOR])
else
    VENDOR="$with_vendor"
    AC_MSG_RESULT([$VENDOR])
fi
AC_SUBST(VENDOR)

INFO_URL='https://www.collaboraoffice.org/'
if test -n "$with_info_url" -a "$with_info_url" != "no"; then
    INFO_URL="$with_info_url"
fi
AC_SUBST(INFO_URL)

ENABLE_IOSAPP=
IOSAPP_BUNDLE_SHORT_VERSION="$COOLWSD_VERSION_MAJOR$COOLWSD_VERSION_MINOR.$COOLWSD_VERSION_MICRO.$COOLWSD_VERSION_NANO"
IOSAPP_BUNDLE_VERSION=
IOSAPP_ENCRYPTION_EXPORT_COMPLIANCE_CODE=d0dfadb4-8ce3-4700-9caf-8fc3544563bd
IOSAPP_USES_NON_EXEMPT_ENCRYPTION=true

if test "$enable_iosapp" = "yes"; then
    ENABLE_IOSAPP=true

    if test -n "$with_iosapp_bundle_version" -a "$with_iosapp_bundle_version" != "no"; then
        case "$with_iosapp_bundle_version" in
            ''|*@<:@!0-9.@:>@*)
                AC_MSG_ERROR([--with-iosapp-bundle-version must be integers optionally separated by periods if provided, got "$with_iosapp_bundle_version"])
                ;;
        esac
        IOSAPP_BUNDLE_VERSION=$with_iosapp_bundle_version
    elif test -f BUNDLE-VERSION; then
        IOSAPP_BUNDLE_VERSION=$(cat BUNDLE-VERSION)
    else
        IOSAPP_BUNDLE_VERSION=1
    fi
    echo $IOSAPP_BUNDLE_VERSION >BUNDLE-VERSION

    if test -n "$with_iosapp_encryption_export_compliance_code"; then
        IOSAPP_ENCRYPTION_EXPORT_COMPLIANCE_CODE=$with_iosapp_encryption_export_compliance_code
    fi

    if test "$with_iosapp_encryption_export_compliance_code" == "no"; then
        IOSAPP_ENCRYPTION_EXPORT_COMPLIANCE_CODE=
        IOSAPP_USES_NON_EXEMPT_ENCRYPTION=false
    fi
fi

# Space-separated source files to exclude from an iOS build - added to at various points later
IOSAPP_EXCLUDED_SOURCE_FILE_NAMES=

# The architectures Xcode builds the iOS app for. Narrowed further down to the one architecture
# of the engine build.
IOSAPP_ARCHS='$(ARCHS_STANDARD)'

AC_SUBST(ENABLE_IOSAPP)
AM_CONDITIONAL([ENABLE_IOSAPP], [test "$ENABLE_IOSAPP" = "true"])
AC_SUBST(IOSAPP_BUNDLE_SHORT_VERSION)
AC_SUBST(IOSAPP_BUNDLE_VERSION)
AC_SUBST(IOSAPP_USES_NON_EXEMPT_ENCRYPTION)
AC_SUBST(IOSAPP_ENCRYPTION_EXPORT_COMPLIANCE_CODE)
AC_SUBST(IOSAPP_EXCLUDED_SOURCE_FILE_NAMES)
AC_SUBST(IOSAPP_ARCHS)

# Check if we are on macOS (darwin) to define "MACOS" in config.h
# We want this to be general, regardless of using --enable-macosapp, and it
# could be potentially extended to handle the other defines like IOS, WASMAPP
# or _WINDOWS (but at least iOS and Windows are using their own config.h)
# The Android app may be configured on macOS too, and it reads this config.h,
# but its code runs on Android, so it is left out.
ENABLE_MACOS=
case "$host_os" in
    darwin*)
        if test "$enable_androidapp" != "yes"; then
            ENABLE_MACOS=true
            AC_DEFINE([MACOS], [1], [Define to 1 if building for macOS])
        fi
        ;;
esac

# Are we building on macOS at all, but eg. only the coolwsd?
AC_SUBST(ENABLE_MACOS)
AM_CONDITIONAL([ENABLE_MACOS], [test "$ENABLE_MACOS" = "true"])

ENABLE_MACOSAPP=

if test "$enable_macosapp" = "yes"; then
   ENABLE_MACOSAPP=true
fi

# Are we building the macOS CODA?
AC_SUBST(ENABLE_MACOSAPP)
AM_CONDITIONAL([ENABLE_MACOSAPP], [test "$ENABLE_MACOSAPP" = "true"])

ENABLE_WINDOWSAPP=

if test "$enable_windowsapp" = "yes"; then
   ENABLE_WINDOWSAPP=true
fi
AC_SUBST(ENABLE_WINDOWSAPP)
AM_CONDITIONAL([ENABLE_WINDOWSAPP], [test "$ENABLE_WINDOWSAPP" = "true"])

AC_MSG_CHECKING([for custom icon theme])
CUSTOM_ICONS_DIRECTORY=
if test -d "$with_icon_theme"; then
    CUSTOM_ICONS_DIRECTORY=`readlink -f $with_icon_theme`
    AC_MSG_RESULT([$CUSTOM_ICONS_DIRECTORY])
else
    AC_MSG_RESULT([no])
fi
AC_SUBST(CUSTOM_ICONS_DIRECTORY)

ENABLE_QTAPP=
if test "$enable_qtapp" = "yes"; then
   ENABLE_QTAPP=true
fi
AC_SUBST(ENABLE_QTAPP)
AM_CONDITIONAL([ENABLE_QTAPP], [test "$ENABLE_QTAPP" = "true"])

dnl The desktop apps show their open documents as tabs, and both draw the tab
dnl strip with the same HTML page out of the browser bundle.
AM_CONDITIONAL([ENABLE_TABSTRIP],
               [test "$ENABLE_QTAPP" = "true" -o "$ENABLE_WINDOWSAPP" = "true"])

ENABLE_QTAPP_TESTS=false
AT_SPI_DRIVER_PATH=
if test "$enable_qtapp_tests" = "yes"; then
    if test "$ENABLE_QTAPP" != "true"; then
        AC_MSG_ERROR([--enable-qtapp-tests requires --enable-qtapp])
    fi
    if test -z "$with_atspi_driver_path"; then
        AC_MSG_ERROR([--enable-qtapp-tests requires --with-atspi-driver-path=<path>])
    fi
    if test ! -f "$with_atspi_driver_path"; then
        AC_MSG_ERROR([AT-SPI driver not found: $with_atspi_driver_path])
    fi
    AT_SPI_DRIVER_PATH="$with_atspi_driver_path"
    ENABLE_QTAPP_TESTS=true
fi
AC_SUBST(AT_SPI_DRIVER_PATH)
AM_CONDITIONAL([ENABLE_QTAPP_TESTS], [test "$ENABLE_QTAPP_TESTS" = "true"])

dnl ENABLE_WASM_FALLBACK means we are building an otherwise normal COOL but with the "WASM fallback"
dnl capability. Compare to ENABLE_WASM.

AM_CONDITIONAL([ENABLE_WASM_FALLBACK], [test -n "$with_wasm_fallback"])
WASM_BUILDDIR="$with_wasm_fallback"
AC_SUBST(WASM_BUILDDIR)
AS_IF([test -n "$with_wasm_fallback"],
      [WASM_SUPPORT_ENABLE=true],
      [WASM_SUPPORT_ENABLE=false])
AC_SUBST(WASM_SUPPORT_ENABLE)

AM_CONDITIONAL([ENABLE_WASM_ADDITIONAL_FILES], [test -n "$with_wasm_additional_files"])
WASM_ADDITIONAL_FILES="$with_wasm_additional_files"
AC_SUBST(WASM_ADDITIONAL_FILES)

AS_IF([test -n "$WASM_ADDITIONAL_FILES" && test ! -d "$WASM_ADDITIONAL_FILES"],
      [AC_MSG_ERROR([No such directory "'"$WASM_ADDITIONAL_FILES"'"])])

dnl ENABLE_WASM means that we are building the WASM "app" that will run locally in the
dnl client when necessary. ENABLE_WASM_FALLBACK and ENABLE_WASM can't both be on simultaneously.

AM_CONDITIONAL([ENABLE_WASM], [test "$host_os" = "emscripten"])
AS_IF([test "$host_os" = "emscripten"],
      [AC_DEFINE([WASMAPP],1,[Define to 1 if this is the WASM app build.])],
      [AC_DEFINE([WASMAPP],0,[Define to 1 if this is the WASM app build.])])

MAX_CONNECTIONS=9999
AS_IF([test -n "$with_max_connections" && test "$with_max_connections" -gt "0"],
      [MAX_CONNECTIONS="$with_max_connections"])
AS_IF([test "$MAX_CONNECTIONS" -lt "3"],
      [MAX_CONNECTIONS="3"])
AC_DEFINE_UNQUOTED([MAX_CONNECTIONS],[$MAX_CONNECTIONS],[Limit the maximum number of open connections])
AC_SUBST(MAX_CONNECTIONS)

MAX_DOCUMENTS=9999
AS_IF([test -n "$with_max_documents" && test "$with_max_documents" -gt "0"],
      [MAX_DOCUMENTS="$with_max_documents"])
AS_IF([test "$MAX_DOCUMENTS" -gt "$MAX_CONNECTIONS"],
      [MAX_DOCUMENTS="$MAX_CONNECTIONS"])
AS_IF([test "$MAX_DOCUMENTS" -lt "2"],
      [MAX_DOCUMENTS="2"])
AC_DEFINE_UNQUOTED([MAX_DOCUMENTS],[$MAX_DOCUMENTS],[Limit the maximum number of open documents])
AC_SUBST(MAX_DOCUMENTS)

LOADLIMIT=
AS_IF([test "$with_load_limit" = "no"],
      [LOADLIMIT=no],
      [test -n "$with_load_limit" && test "$with_load_limit" != "yes"],
      [LOADLIMIT="$with_load_limit"])
AC_SUBST(LOADLIMIT)

FEEDBACK_URL=

if test -n "$with_feedback_url"; then
   FEEDBACK_URL=$with_feedback_url
fi

AC_DEFINE_UNQUOTED([FEEDBACK_URL],["$FEEDBACK_URL"],[User feedback URL.])

ACCESSIBILITY_STATEMENT_URL=

if test -n "$with_accessibility_statement_url"; then
   ACCESSIBILITY_STATEMENT_URL=$with_accessibility_statement_url
fi

AC_SUBST(ACCESSIBILITY_STATEMENT_URL)
AC_DEFINE_UNQUOTED([ACCESSIBILITY_STATEMENT_URL],["$ACCESSIBILITY_STATEMENT_URL"],[Default value of the accessibility statement URL.])

INFOBAR_URL=
if test -n "$with_infobar_url"; then
   INFOBAR_URL=$with_infobar_url
fi

AC_DEFINE_UNQUOTED([INFOBAR_URL],["$INFOBAR_URL"],[Infobar URL.])

WELCOME_CONFIG_FRAGMENT=
HOME_MODE_CONFIGURATION=
ENABLE_WELCOME_MESSAGE=0
WELCOME_URL=
CONFIG_INTERFACE_FRAGMENT=
if test -n "$with_welcome_url"; then
    WELCOME_URL=$with_welcome_url
    ENABLE_WELCOME_MESSAGE=1
    HOME_MODE_CONFIGURATION="<home_mode>
        <enable desc=\"Home users can enable this setting, which in turn disables welcome screen and user feedback popups, but also limits concurrent open connections to 20 and concurrent open documents to 10. The default means that number of concurrent open connections and concurrent open documents are unlimited, but welcome screen and user feedback cannot be switched off.\" type=\"bool\" default=\"false\">false</enable>
    </home_mode>"
else
    WELCOME_CONFIG_FRAGMENT="<enable type=\"bool\" desc=\"Controls whether the welcome screen should be shown to the users on new install and updates. When enabled, your custom welcome screen must be created at /usr/share/coolwsd/browser/dist/welcome/welcome.html.\" default=\"false\">false</enable>"
    CONFIG_INTERFACE_FRAGMENT="<brandProductName desc=\"Change the displayed name the application will have for the user.\" type=\"string\"></brandProductName>
    <brandProductURL desc=\"Change the product URL, empty makes disable the link\" type=\"string\">https://www.collaboraoffice.com</brandProductURL>
    <logoURL desc=\"Change the URL of the logo used by Collabora Office, use none to hide it.\" type=\"string\"></logoURL>"
fi

AC_SUBST([WELCOME_CONFIG_FRAGMENT])
AM_SUBST_NOTMAKE(WELCOME_CONFIG_FRAGMENT)
AC_SUBST([HOME_MODE_CONFIGURATION])
AM_SUBST_NOTMAKE(HOME_MODE_CONFIGURATION)
AC_SUBST([CONFIG_INTERFACE_FRAGMENT])
AM_SUBST_NOTMAKE(CONFIG_INTERFACE_FRAGMENT)
AC_DEFINE_UNQUOTED([ENABLE_WELCOME_MESSAGE],$ENABLE_WELCOME_MESSAGE,[Should the Release notes message be shown on upgrade])
AM_CONDITIONAL([ENABLE_WELCOME_MESSAGE], [test "$ENABLE_WELCOME_MESSAGE" = "1"])
AC_DEFINE_UNQUOTED([WELCOME_URL],["$WELCOME_URL"],[The welcome url of the build.])

# Test for build environment

CXXFLAGS="$CXXFLAGS -Wall -Wextra -Woverloaded-virtual -Wshadow -Wundef"

# Xcode turns this on for CODA-M, so a clang build on Linux finds the same narrowing that the
# macOS build would warn about. gcc has no such warning. On a 32-bit target, such as wasm32 for
# Emscripten, long and std::size_t are 32 bits, so there the warning would report a different set
# of conversions. WARNING_CXXFLAGS also goes to the gbuild targets.
AC_CHECK_SIZEOF([void *])
WARNING_CXXFLAGS=
if test "$cxx_clang" = true -a "$ac_cv_sizeof_void_p" = 8; then
    WARNING_CXXFLAGS="-Wshorten-64-to-32"
fi
AC_SUBST(WARNING_CXXFLAGS)
CXXFLAGS="$CXXFLAGS $WARNING_CXXFLAGS"

# Clang 20 and older ignore a pragma that turns on the thread safety analysis, so the warning has
# to be on in the command line.
if test "$cxx_clang" = true; then
    CXXFLAGS="$CXXFLAGS -Wthread-safety-analysis"
fi

CFLAGS="$CFLAGS -Wall -Wextra"

AC_MSG_CHECKING([whether to use extra compiler hardening flags])
enable_hardening=yes
if test "$enable_hardening_flags" = no -o "$host_os" = "emscripten" -o "x$with_sanitizer" != "x" -o "$external_toolchain_app" = "yes"; then
    enable_hardening=no
fi
case "$enable_fuzzers" in
    no|"") ;;
    *) enable_hardening=no ;;
esac
if test "$enable_hardening" = no; then
    AC_MSG_RESULT([no])
 else
    AC_MSG_RESULT([yes])

    AC_LANG_PUSH([C])
    AC_MSG_CHECKING([whether $CC supports -grecord-gcc-switches])
    save_CFLAGS=$CFLAGS
    CFLAGS="$CFLAGS -Werror -grecord-gcc-switches"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -grecord-gcc-switches"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS

    AC_MSG_CHECKING([whether $CC supports -D_FORTIFY_SOURCE=2])
    save_CFLAGS=$CFLAGS
    # Probe with optimization on. Ubuntu's gcc defines _FORTIFY_SOURCE=3 itself
    # when optimizing unless a driver-visible -D/-U_FORTIFY_SOURCE is given, and
    # the -Wp, spellings are not visible to it. There the macro gets redefined
    # and the probe fails, which is right: the compiler already fortifies.
    CFLAGS="$CFLAGS -O2 -Werror -Wp,-U_FORTIFY_SOURCE -Wp,-D_FORTIFY_SOURCE=2"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM([[#include <string.h>]], [[return 0;]])],
        [fortify_source_works=yes],
        [fortify_source_works=no])
    # Probe again with the passed-in CFLAGS the build will actually use, because if those do not
    # enable optimization, setting _FORTIFY_SOURCE would later warn/error during the build:
    CFLAGS="$save_CFLAGS -Werror -Wp,-U_FORTIFY_SOURCE -Wp,-D_FORTIFY_SOURCE=2"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM([[#include <string.h>]], [[return 0;]])],
        [],
        [fortify_source_works=no])
    CFLAGS=$save_CFLAGS
    if test "$fortify_source_works" = yes; then
        AC_MSG_RESULT([yes])
        HARDENING_CFLAGS="$HARDENING_CFLAGS -Wp,-U_FORTIFY_SOURCE -Wp,-D_FORTIFY_SOURCE=2"
    else
        AC_MSG_RESULT([no])
    fi

    AC_MSG_CHECKING([whether $CC supports -D_GLIBCXX_ASSERTIONS])
    save_CFLAGS=$CFLAGS
    CFLAGS="$CFLAGS -Werror -Wp,-D_GLIBCXX_ASSERTIONS"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -Wp,-D_GLIBCXX_ASSERTIONS"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS

    AC_MSG_CHECKING([whether $CC supports -fstack-protector-strong])
    save_CFLAGS=$CFLAGS
    CFLAGS="$CFLAGS -Werror -fstack-protector-strong"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -fstack-protector-strong"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS

    AC_MSG_CHECKING([whether $CC supports -fstack-clash-protection])
    save_CFLAGS=$CFLAGS
    CFLAGS="$CFLAGS -Werror -fstack-clash-protection"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -fstack-clash-protection"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS

    AC_MSG_CHECKING([whether $CC supports -fcf-protection])
    save_CFLAGS=$CFLAGS
    CFLAGS="$CFLAGS -Werror -fcf-protection"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -fcf-protection"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS

    AC_MSG_CHECKING([for full RELRO linker support])
    save_LDFLAGS=$LDFLAGS
    LDFLAGS="$LDFLAGS -Wl,-z,relro,-z,now"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_LDFLAGS="$HARDENING_LDFLAGS -Wl,-z,relro,-z,now"],
        [AC_MSG_RESULT([no])])
    LDFLAGS=$save_LDFLAGS

    dnl Drop DT_NEEDED entries for libraries whose symbols are not actually
    dnl used (e.g. the -lcap that AC_SEARCH_LIBS adds to the global LIBS ends up
    dnl on every binary, but only the forkit/kit call libcap). This lands in
    dnl LDFLAGS, ahead of $(LDADD)/$(LIBS) on the link line, so those unused
    dnl dependencies are pruned. The RHEL7 CI toolchain does not default to it.
    AC_MSG_CHECKING([whether the linker supports -Wl,--as-needed])
    save_LDFLAGS=$LDFLAGS
    LDFLAGS="$LDFLAGS -Wl,--as-needed"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_LDFLAGS="$HARDENING_LDFLAGS -Wl,--as-needed"],
        [AC_MSG_RESULT([no])])
    LDFLAGS=$save_LDFLAGS

    AC_MSG_CHECKING([whether $CC supports -fPIE -pie])
    save_CFLAGS=$CFLAGS
    save_LDFLAGS=$LDFLAGS
    CFLAGS="$CFLAGS -Werror -fPIE"
    LDFLAGS="$LDFLAGS -pie"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM(, [[return 0;]])],
        [AC_MSG_RESULT([yes]); HARDENING_CFLAGS="$HARDENING_CFLAGS -fPIE"; HARDENING_EXECUTABLE_LDFLAGS="-pie"],
        [AC_MSG_RESULT([no])])
    CFLAGS=$save_CFLAGS
    LDFLAGS=$save_LDFLAGS

    AC_LANG_POP([C])

    CFLAGS="$CFLAGS $HARDENING_CFLAGS"
    CXXFLAGS="$CXXFLAGS $HARDENING_CFLAGS"
    LDFLAGS="$LDFLAGS $HARDENING_LDFLAGS $HARDENING_EXECUTABLE_LDFLAGS"
fi

# Code Coverage.
AC_MSG_CHECKING([whether code-coverage is enabled])
if test "x$with_coverage" != "x"; then

    AC_DEFUN([AC_PROG_LCOV], [AC_CHECK_PROG(LCOV,lcov,yes)])
    AC_PROG_LCOV
    if test x"${LCOV}" = x"yes" ; then
        AC_MSG_RESULT([yes ($with_coverage)])
        CODE_COVERAGE=1
        CXXFLAGS="$CXXFLAGS --coverage"
        CFLAGS="$CFLAGS --coverage"
        LDFLAGS="$LDFLAGS -Wl,--dynamic-list-data --coverage"
        coverage_msg="Code-Coverage is enabled"
    else
        AC_MSG_ERROR([Please install lcov (v1.16 preferred) to enable code-coverage])
    fi

else
    AC_MSG_RESULT([no])
    CODE_COVERAGE=0
    coverage_msg="Code-Coverage is disabled"
fi
AC_DEFINE_UNQUOTED([CODE_COVERAGE],[$CODE_COVERAGE],[Define to 1 if this is a code-coverage build.])
AM_CONDITIONAL([ENABLE_CODE_COVERAGE], [test "$CODE_COVERAGE" = "1"])

# Fuzzing.
AC_MSG_CHECKING([fuzzer engine])
case "$enable_fuzzers" in
    yes|libfuzzer)
        FUZZER_ENGINE=libfuzzer
        AC_MSG_RESULT([libfuzzer])
        if test "x$with_sanitizer" != "x"; then
            with_sanitizer="$with_sanitizer,fuzzer-no-link"
        else
            with_sanitizer="fuzzer-no-link"
        fi
        LIBFUZZER=1
        CXXFLAGS="$CXXFLAGS -O3"
        ;;
    afl)
        FUZZER_ENGINE=afl
        AC_MSG_RESULT([afl])
        AFL_CXX=""
        for afl_compiler in afl-clang-lto++ afl-clang-fast++ afl-c++ ; do
            if command -v $afl_compiler >/dev/null 2>&1; then
                AFL_CXX=$afl_compiler
                break
            fi
        done
        if test -z "$AFL_CXX"; then
            AC_MSG_ERROR([AFL++ compiler not found in PATH (tried afl-clang-lto++, afl-clang-fast++, afl-c++)])
        fi
        AFL_CC=$(echo "$AFL_CXX" | sed 's/++$//')
        AC_MSG_NOTICE([using AFL++ compiler: CXX=$AFL_CXX CC=$AFL_CC])
        if test "x$with_sanitizer" != "x"; then
            with_sanitizer="$with_sanitizer,fuzzer-no-link"
        else
            with_sanitizer="fuzzer-no-link"
        fi
        # The _san variant must use afl-clang-fast++, find it explicitly
        AFL_CLANG_FAST_CXX=""
        AFL_CLANG_FAST_CC=""
        for afl_san_compiler in afl-clang-fast++ ; do
            if command -v $afl_san_compiler >/dev/null 2>&1; then
                AFL_CLANG_FAST_CXX=$afl_san_compiler
                AFL_CLANG_FAST_CC=$(echo "$afl_san_compiler" | sed 's/++$//')
                break
            fi
        done
        if test -z "$AFL_CLANG_FAST_CXX"; then
            AC_MSG_ERROR([afl-clang-fast++ not found (required for sanitizer variant)])
        fi
        AC_MSG_NOTICE([AFL++ san compiler: $AFL_CLANG_FAST_CXX])
        # AFL++ needs libAFLDriver.a to provide main() for LLVMFuzzerTestOneInput harnesses
        AFL_DRIVER_LIB=""
        for dir in $(dirname $(command -v $AFL_CXX))/../lib/afl /usr/local/lib/afl /usr/lib/afl ; do
            if test -f "$dir/libAFLDriver.a"; then
                AFL_DRIVER_LIB="$dir/libAFLDriver.a"
                break
            fi
        done
        if test -z "$AFL_DRIVER_LIB"; then
            AC_MSG_ERROR([libAFLDriver.a not found (needed to link LLVMFuzzerTestOneInput harnesses)])
        fi
        AC_MSG_NOTICE([AFL++ driver: $AFL_DRIVER_LIB])
        LIBFUZZER=1
        CXXFLAGS="$CXXFLAGS -O3"
        ;;
    no|"")
        FUZZER_ENGINE=""
        AFL_DRIVER_LIB=""
        AC_MSG_RESULT([none])
        LIBFUZZER=0
        ;;
    *)
        AC_MSG_ERROR([unknown fuzzer engine '$enable_fuzzers' (use 'libfuzzer' or 'afl')])
        ;;
esac
if test "$LIBFUZZER" = "1" -a "$enable_lto" != "no"; then
    # We use LTO for both libFuzzer and AFL. Unfortunately, with ThinLTO,
    # via either ld.bfd's LLVMgold plugin or lld's native ThinLTO, crash on
    # this codebase under clang/lld 18, but full -flto via lld links cleanly.
    # -Wl,--no-gc-sections works around a clang/lld LTO+ASan bug where
    # .text.asan.module_dtor.* sections are GC'd while still referenced from
    # .fini_array, breaking the link.
    # Verify the toolchain supports the link recipe up-front. The flags are
    # NOT added to global LDFLAGS, rather they are exported as @FUZZER_LDFLAGS@
    # for fuzzer/Makefile.am to apply per-target, so test/ binaries built under
    # --enable-fuzzers don't pay the LTO link cost (we want them for sanity checks).
    AC_MSG_CHECKING([for working -flto -fuse-ld=lld -Wl,--no-gc-sections (required by fuzzer build)])
    fuzzer_check_saved_LDFLAGS=$LDFLAGS
    LDFLAGS="$LDFLAGS -flto -fuse-ld=lld -Wl,--no-gc-sections"
    AC_LANG_PUSH([C++])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([], [])],
        [AC_MSG_RESULT([yes])
         FUZZER_LDFLAGS="-flto -fuse-ld=lld -Wl,--no-gc-sections"],
        [AC_MSG_RESULT([no])
         AC_MSG_ERROR([the fuzzer build requires a C++ toolchain that links with '-flto -fuse-ld=lld -Wl,--no-gc-sections'; install lld (e.g. apt install lld) and a clang/gcc that supports -flto, or omit --enable-fuzzers])])
    AC_LANG_POP([C++])
    LDFLAGS=$fuzzer_check_saved_LDFLAGS
elif test "$LIBFUZZER" = "1"; then
    AC_MSG_NOTICE([LTO disabled for the fuzzer build (--disable-lto); links will be faster but fuzzing slower])
fi
AC_DEFINE_UNQUOTED([LIBFUZZER],[$LIBFUZZER],[Define to 1 if this is a fuzzer build.])
AM_CONDITIONAL([ENABLE_FUZZERS], [test "$LIBFUZZER" = "1"])
AM_CONDITIONAL([ENABLE_AFL], [test "$FUZZER_ENGINE" = "afl"])
AM_CONDITIONAL([ENABLE_FUZZER_LTO], [test "$LIBFUZZER" = "1" -a "$enable_lto" != "no"])
AC_SUBST([FUZZER_ENGINE])
AC_SUBST([FUZZER_LDFLAGS])
AC_SUBST([AFL_DRIVER_LIB])
AC_SUBST([AFL_CXX])
AC_SUBST([AFL_CC])
AC_SUBST([AFL_CLANG_FAST_CXX])
AC_SUBST([AFL_CLANG_FAST_CC])

# Sanitizers.
CXXFLAGS_CXXSTD=
AC_MSG_CHECKING([whether to turn sanitizers on])
if test "x$with_sanitizer" != "x"; then
    AC_MSG_RESULT([yes ($with_sanitizer)])
    LIBSAN=-static-libasan
    if test "x$enable_fuzzers" != "x"; then
        # With the fuzzers, keep the -O3 set in the engine branch.
        OPT_FLAGS=""
    else
        OPT_FLAGS="-O1 -fno-omit-frame-pointer"
    fi
    for flag in -static-libasan -static-libsan ; do
        AC_MSG_CHECKING([whether to use $flag])
        save_CXXFLAGS=$CXXFLAGS
        CXXFLAGS="$CXXFLAGS $OPT_FLAGS -fsanitize=$with_sanitizer -frtti $flag"
        AC_LANG_PUSH([C++])
        AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
            ]])],[CXXFLAGS_CXXSTD=$flag])
        AC_LANG_POP([C++])
        CXXFLAGS=$save_CXXFLAGS
        if test -n "$CXXFLAGS_CXXSTD"; then
            LIBSAN=$flag
            AC_MSG_RESULT([yes ($LIBSAN)])
            break
        else
            AC_MSG_RESULT([no])
        fi
    done
    # Suppress library-only sanitizer noise (e.g. libstdc++'s well-defined
    # unsigned wraparound flagged by UBSan's unsigned-integer-overflow) without
    # disabling the checks for our own code; see sanitize-ignore.txt. The
    # ignore list applies to every --with-sanitizer build (main build and all
    # fuzzer variants). -fsanitize-ignorelist is a clang feature, so probe for
    # it and skip it on compilers (e.g. GCC) that do not understand it.
    SANITIZER_IGNORELIST="$(cd "$srcdir" && pwd)/sanitize-ignore.txt"
    SANITIZER_IGNORELIST_FLAG=""
    AC_MSG_CHECKING([whether $CXX supports -fsanitize-ignorelist])
    save_CXXFLAGS=$CXXFLAGS
    CXXFLAGS="$CXXFLAGS -fsanitize=$with_sanitizer -fsanitize-ignorelist=$SANITIZER_IGNORELIST"
    AC_LANG_PUSH([C++])
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([], [])],
                      [SANITIZER_IGNORELIST_FLAG="-fsanitize-ignorelist=$SANITIZER_IGNORELIST"
                       AC_MSG_RESULT([yes])],
                      [AC_MSG_RESULT([no])])
    AC_LANG_POP([C++])
    CXXFLAGS=$save_CXXFLAGS

    SANITIZER_FLAGS="$OPT_FLAGS -fsanitize=$with_sanitizer $SANITIZER_IGNORELIST_FLAG $LIBSAN"
    CXXFLAGS="$CXXFLAGS -frtti $SANITIZER_FLAGS"
    CFLAGS="$CFLAGS $SANITIZER_FLAGS"
else
    AC_MSG_RESULT([no])
fi
ENABLE_RUNTIME_OPTIMIZATIONS=
for i in $CXX $CXXFLAGS; do
    case $i in
    -fsanitize=*)
        ENABLE_RUNTIME_OPTIMIZATIONS=no
        break
        ;;
    esac
done
if test "$ENABLE_RUNTIME_OPTIMIZATIONS" != no; then
    AC_DEFINE([ENABLE_RUNTIME_OPTIMIZATIONS],1,[Define to 1 if this is not a sanitizers build.])
fi

# Check for >= C++20 support.
HAVE_CXXSTD=
CXXFLAGS_CXXSTD=
if test "$external_toolchain_app" != "yes"; then
    engine_config_host_mk="${engine_builddir:-$ENGINE_BUILDDIR}/config_host.mk"
    if test -f "$engine_config_host_mk"; then
        CXXFLAGS_CXXSTD=`sed -n 's/^export CXXFLAGS_CXX11=//p' "$engine_config_host_mk"`
    fi
    if test -n "$CXXFLAGS_CXXSTD"; then
        HAVE_CXXSTD=TRUE
        AC_MSG_NOTICE([taking the C++ standard from the engine: $CXXFLAGS_CXXSTD])
    else
        AC_MSG_CHECKING([whether $CXX supports C++20])
        for flag in -std=c++20 -std=c++2a ; do
            save_CXXFLAGS=$CXXFLAGS
            CXXFLAGS="$CXXFLAGS $flag -Werror"
            AC_LANG_PUSH([C++])
            AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
                #include <algorithm>
                #include <functional>
                #include <vector>
                void f(std::vector<int> & v, std::function<bool(int, int)> fn) {
                    std::sort(v.begin(), v.end(), fn);
                }
                ]])],[CXXFLAGS_CXXSTD=$flag])
            AC_LANG_POP([C++])
            CXXFLAGS=$save_CXXFLAGS
            if test -n "$CXXFLAGS_CXXSTD"; then
                HAVE_CXXSTD=TRUE
                break
            fi
        done
        if test "$HAVE_CXXSTD" = TRUE; then
            AC_MSG_RESULT([yes ($CXXFLAGS_CXXSTD)])
        else
            AC_MSG_RESULT([no])
            AC_MSG_ERROR(Compiler doesn't support C++20)
        fi
    fi
fi

# Check if we have clang, rather than gcc, which
# doesn't like -pthread on the linker command-line.
HAVE_CLANG=false
if test "$external_toolchain_app" != "yes"; then
    AC_MSG_CHECKING([whether the compiler is clang])
    AC_COMPILE_IFELSE([AC_LANG_SOURCE([
        #if !defined(__clang__)
        #error not clang
        #endif
    ])],
                        [AC_MSG_RESULT([yes])
                        HAVE_CLANG=true],
                        [AC_MSG_RESULT([no])])
fi
if test "$HAVE_CLANG" = true; then
    AC_DEFINE([HAVE_CLANG],1,[whether the C++ compiler is clang])
else
    AC_DEFINE([HAVE_CLANG],0,[whether the C++ compiler is clang])
fi
AM_CONDITIONAL([HAVE_CLANG], [$HAVE_CLANG])
AC_SUBST(HAVE_CLANG)

CXXFLAGS="$CXXFLAGS $CXXFLAGS_CXXSTD"

AS_IF([test -n "$LOKIT_PATH"],
      [CPPFLAGS="$CPPFLAGS -I${LOKIT_PATH}"])
lokit_msg="$LOKIT_PATH"

AS_IF([test "$ENABLE_IOSAPP" != "true" -a "$ENABLE_ANDROIDAPP" != "true"],
      [AC_MSG_CHECKING([for CollaboraOffice path])
      if test -n "$with_lo_path"; then
          # strip trailing '/' from LO_PATH, 'ln -s' with such path will otherwise fail
          if test "$ENABLE_WINDOWSAPP" != "true"; then
              # The path may not exist yet when a package is built, and
              # BSD readlink prints nothing for a missing path, so only
              # canonicalize what is there.
              lo_path_given=${with_lo_path%/}
              if test -e "$lo_path_given"; then
                  LO_PATH=`readlink -f "$lo_path_given"`
              else
                  LO_PATH=$lo_path_given
              fi
          else
              # LO_PATH is the path used at run-time to find the
              # CollaboraOffice shared libraries. When running configure
              # for CODA-W, LO_PATH will be used only at compilation
              # time. Thus it should be a Windows path and not a WSL
              # one. Additionally, because it is used by the Visual
              # Studio project in an xcopy command line, it should use
              # backslashes as path separators.
              LO_PATH="$with_lo_path"
          fi
          AC_MSG_RESULT([given])
      else
          AC_MSG_RESULT([not given])
          AS_IF([test "$LIBFUZZER" != "1"],
                [AC_MSG_ERROR([CollaboraOffice path must be configured: --with-lo-path])])
      fi
      ])

SYSTEMPLATE_PATH=not-set
have_lo_path=false
AC_MSG_CHECKING([whether to run tests against a CollaboraOffice])
if test -n "$with_lo_path"; then
    if test `uname -s` = Darwin; then
        version_file="$with_lo_path/Contents/Resources/versionrc"
    elif test "$ENABLE_WINDOWSAPP" = "true"; then
        # --with-lo-path is a Windows path (e.g. L:\...) used at run-time;
        # check via the WSL/Cygwin form of the same instdir under LOBUILDDIR.
        # On Windows the file is version.ini, not versionrc.
        version_file="$LOBUILDDIR/instdir/program/version.ini"
    else
        version_file="$with_lo_path/program/versionrc"
    fi
    if test -f $version_file; then
        JAILS_PATH="\${abs_top_builddir}/jails"
        SYSTEMPLATE_PATH="\${abs_top_builddir}/systemplate"
        if test `uname -s` != Darwin; then
            CACHE_PATH="\${abs_top_builddir}/cache"
        fi
        have_lo_path=true
        lo_msg="test against $LO_PATH"
        AC_MSG_RESULT([yes])
    elif test "$ENABLE_DEBUG" = "true"; then
        # In a debug build --with-lo-path is expected to point at a real
        # build-time installation that "make run" can launch.  In a
        # production/packaging build it is the run-time install path
        # (e.g. /opt/collaboraoffice/) baked into coolwsd, which does
        # not need to exist at configure time.
        AC_MSG_ERROR([bad --with-lo-path; file does not exist: $version_file])
    else
        lo_msg="no integration tests"
        AC_MSG_RESULT([no])
    fi
else
    lo_msg="no integration tests"
    AC_MSG_RESULT([no])
fi

# check if the --with-lo-path is set correctly
if test "$enable_macosapp" = "yes" ; then
    AC_MSG_CHECKING([whether --with-lo-path contains a working installation])
    lo_path_frameworks="$LO_PATH/Contents/Frameworks"
    CHK_FILE_VAR(lo_path_frameworks,libsofficeapp.dylib libmergedlo.dylib,lokit) dnl check presence of any of these dylibs
fi

AC_SUBST(LO_PATH)
AC_DEFINE_UNQUOTED([LO_PATH],["$LO_PATH"],[Path to CollaboraOffice installation])
AC_SUBST(JAILS_PATH)
AC_SUBST(CACHE_PATH)
AC_SUBST(SYSTEMPLATE_PATH)
AM_CONDITIONAL(HAVE_LO_PATH,[test "$have_lo_path" = "true"])

dnl POCO is built as a third-party library in the engine.  For non-mobile
dnl builds, POCOINCLUDE/POCOLIB are not set yet; derive them from the engine
dnl build tree (the same one --with-lo-builddir points at, defaulting to
dnl "engine").  Prefer POCO from the engine workdir, and fall back to a system
dnl POCO if it has not been built there.
AS_IF([test -z "$POCOINCLUDE" -a -n "$with_lo_builddir"],
      [poco_engine_builddir=`readlink -f "$with_lo_builddir"`
       POCOINCLUDE="$poco_engine_builddir/workdir/UnpackedTarball/poco/include"
       POCOLIB="$poco_engine_builddir/workdir/LinkTarget/StaticLibrary"],
      [poco_engine_builddir=$engine_builddir])

AS_IF([test -n "$POCOINCLUDE" -a -f "$POCOINCLUDE/Poco/Net/WebSocket.h"],
      [AC_MSG_NOTICE([using POCO built in the engine: $POCOLIB])
       CPPFLAGS="$CPPFLAGS -isystem ${POCOINCLUDE}"
       LDFLAGS="$LDFLAGS -L${POCOLIB}"
       ONLINE_MATCH_ENGINE_STDLIB_ABI([$poco_engine_builddir])],
      [AC_MSG_NOTICE([POCO not found in the engine workdir, falling back to system POCO])
       POCOINCLUDE=
       POCOLIB=])

dnl POCO's NetSSL and Crypto are compiled in the engine against its OpenSSL, so
dnl link that bundled OpenSSL when present, else fall back to the system one.
AS_IF([test -n "$with_lo_builddir"],
      [openssl_engine_builddir=`readlink -f "$with_lo_builddir"`
       OPENSSL_ENGINE_INCLUDE="$openssl_engine_builddir/workdir/UnpackedTarball/openssl/include"
       OPENSSL_ENGINE_LIB="$openssl_engine_builddir/workdir/UnpackedTarball/openssl"])

AS_IF([test -n "$OPENSSL_ENGINE_LIB" -a -f "$OPENSSL_ENGINE_LIB/libssl.a"],
      [AC_MSG_NOTICE([using OpenSSL built in the engine: $OPENSSL_ENGINE_LIB])
       CPPFLAGS="$CPPFLAGS -isystem ${OPENSSL_ENGINE_INCLUDE}"
       LDFLAGS="$LDFLAGS -L${OPENSSL_ENGINE_LIB}"],
      [AC_MSG_NOTICE([OpenSSL not built in the engine workdir, falling back to system OpenSSL])
       OPENSSL_ENGINE_INCLUDE=
       OPENSSL_ENGINE_LIB=])

AS_IF([test -n "$ZSTDINCLUDE"],
      [CPPFLAGS="$CPPFLAGS -isystem ${ZSTDINCLUDE}"])

AS_IF([test -n "$ZSTDLIB"],
      [LDFLAGS="$LDFLAGS -L${ZSTDLIB}"])

AS_IF([test -n "$LIBPNG_INCLUDES"],
      [CPPFLAGS="$CPPFLAGS -isystem ${LIBPNG_INCLUDES}"])

AS_IF([test -n "$LIBPNG_LIBS"],
      [LDFLAGS="$LDFLAGS -L${LIBPNG_LIBS}"])

AS_IF([test `uname -s` != Darwin],
      [AC_SEARCH_LIBS([dlopen],
                      [dl dld],
                      [],
                      [AC_MSG_ERROR([dlopen not found])])])

dnl The Linux build: the coolwsd/coolforkit-ns server, and the Qt front-end used
dnl for the Flatpak and Snap packages.  (The native app builds - iOS, Android,
dnl Windows, macOS - and the WASM build take every third-party library from the
dnl engine via their own project files and are handled further up.)
dnl
dnl For each third-party library that the engine can bundle, link the engine's
dnl own copy when it built one, otherwise fall back to the system copy.  Which of
dnl the two happens is decided by how the engine was configured: the server build
dnl (engine/distro-configs/CPLinux-LOKit.conf) bundles libpng, zstd and Cppunit,
dnl while the Flatpak and Snap builds configure the engine --with-system-libpng,
dnl --with-system-zstd and --with-system-cppunit and rely on the runtime's copies.
dnl This mirrors how POCO and OpenSSL are picked up above.
AS_IF([test "$ENABLE_IOSAPP" != "true" -a "$ENABLE_ANDROIDAPP" != "true" -a "$ENABLE_WINDOWSAPP" != "true" -a "$ENABLE_MACOSAPP" != "true" -a "$host_os" != "emscripten"],
      [engine_workdir=`readlink -f "$with_lo_builddir"`/workdir
dnl    libpng.  The engine builds it as the static liblibpng.a (a double "lib"
dnl    prefix, hence -llibpng); it pulls in zlib symbols, so it must precede the
dnl    system zlib on the link line (see the *_LIBS order in Makefile.am).
       AS_IF([test -f "$engine_workdir/LinkTarget/StaticLibrary/liblibpng.a"],
             [AC_MSG_NOTICE([using libpng built in the engine])
              PNG_CFLAGS="-isystem $engine_workdir/UnpackedTarball/libpng"
              PNG_LIBS="-L$engine_workdir/LinkTarget/StaticLibrary -llibpng"],
             [AC_MSG_NOTICE([libpng not built in the engine, using the system libpng])
              PKG_CHECK_MODULES([PNG], [libpng])])
dnl    zstd (tile compression), same engine-or-system choice as libpng.
       AS_IF([test -f "$engine_workdir/LinkTarget/StaticLibrary/libzstd.a"],
             [AC_MSG_NOTICE([using zstd built in the engine])
              ZSTD_CFLAGS="-isystem $engine_workdir/UnpackedTarball/zstd/lib"
              ZSTD_LIBS="-L$engine_workdir/LinkTarget/StaticLibrary -lzstd"],
             [AC_MSG_NOTICE([zstd not built in the engine, using the system zstd])
              PKG_CHECK_MODULES([ZSTD], [libzstd >= 1.4.0])])
dnl    zlib (deflated HTTP / web-page serving) always comes from the system; the
dnl    engine links the system zlib too (--with-system-zlib in every config).
       PKG_CHECK_MODULES([ZLIB], [zlib])

dnl    Cppunit, needed by the test suite only.  Unlike libpng and zstd the engine
dnl    builds it as a shared library, and leaves it in its workdir instead of
dnl    installing it, so the test binaries and the dlopened unit-test modules need
dnl    an rpath into that directory to find it at run time.
       AS_IF([test "$enable_tests" != "no"],
             [cppunit_engine_libdir="$engine_workdir/UnpackedTarball/cppunit/src/cppunit/.libs"
              AS_IF([test -f "$cppunit_engine_libdir/libcppunit.so"],
                    [AC_MSG_NOTICE([using Cppunit built in the engine])
                     CPPUNIT_CFLAGS="-isystem $engine_workdir/UnpackedTarball/cppunit/include"
                     CPPUNIT_LIBS="-L$cppunit_engine_libdir -Wl,-rpath,$cppunit_engine_libdir -lcppunit"],
                    [AC_MSG_NOTICE([Cppunit not built in the engine, using the system Cppunit])
                     PKG_CHECK_MODULES([CPPUNIT], [cppunit])])])
       ])
AC_SUBST([PNG_CFLAGS])
AC_SUBST([PNG_LIBS])
AC_SUBST([ZSTD_CFLAGS])
AC_SUBST([ZSTD_LIBS])
AC_SUBST([CPPUNIT_CFLAGS])
AC_SUBST([CPPUNIT_LIBS])

CAP_LIBS=
AS_IF([test "$ENABLE_WINDOWSAPP" != "true"],
      [# Check if the platform supports Capabilities
       AC_CHECK_HEADERS([sys/capability.h],
           [ have_capability_h=yes ],
           [ have_capability_h=no ])

       AS_IF([test "x$have_capability_h" = xyes], [
           dnl If the header is found, proceed to look for the libcap library:
           AC_SEARCH_LIBS([cap_get_proc], [cap],
           [
               dnl If found, define a macro we can test in our code
               AC_DEFINE([HAVE_LIBCAP], [1], [Define to 1 if libcap (cap_get_proc) is available])
               AS_IF([test "$ac_cv_search_cap_get_proc" != 'none required'],
                     [CAP_LIBS=$ac_cv_search_cap_get_proc])
           ],
           [
               AC_MSG_ERROR([libcap not available?])
           ])
       ], [
           AC_MSG_WARN([sys/capability.h not found; skipping capabilities.])
       ])
      ]
)
AC_SUBST([CAP_LIBS])

dnl config for qtapp frontend for cool
AS_IF([test "$ENABLE_QTAPP" = true],
      [
       PKG_CHECK_MODULES([QT6], [Qt6Core >= 6.6 Qt6Widgets Qt6Gui Qt6Network Qt6WebSockets Qt6WebEngineCore >= 6.8 Qt6WebChannel Qt6WebEngineWidgets Qt6DBus Qt6PrintSupport])
       PKG_CHECK_MODULES([GLIB], [glib-2.0])

       dnl With the private QtGui headers, a window that draws its own frame on Wayland can
       dnl tell the compositor where its shadow is. An outline is drawn as a fallback.
       QT6_INCLUDE_DIR=$($PKG_CONFIG --variable=includedir Qt6Gui)
       QT6_GUI_VERSION=$($PKG_CONFIG --modversion Qt6Gui)
       QT6_CFLAGS="$QT6_CFLAGS -I$QT6_INCLUDE_DIR/QtCore/$QT6_GUI_VERSION -I$QT6_INCLUDE_DIR/QtGui/$QT6_GUI_VERSION"

       dnl On 64-bit Arm, Qt's qyieldcpu.h calls __yield, which clang has as a builtin but declares
       dnl only in <arm_acle.h>. Qt does not include that header, so it is included here.
       if test "$cxx_clang" = true -a "$host_cpu" = aarch64; then
             QT6_CFLAGS="$QT6_CFLAGS -include arm_acle.h"
       fi
       AC_MSG_CHECKING([for the private QtGui headers])
       if test -f "$QT6_INCLUDE_DIR/QtGui/$QT6_GUI_VERSION/QtGui/qpa/qplatformwindow_p.h"; then
             AC_MSG_RESULT([yes])
       else
             AC_MSG_RESULT([no, window frames on Wayland get an outline, not a shadow])
       fi

       dnl Locate qtpaths6 for Qt6 tool discovery
       dnl FreeBSD ports keep the Qt tools out of the PATH, under
       dnl /usr/local/lib/qt6/bin.
       AC_PATH_PROGS([QTPATHS6], [qtpaths6 qtpaths], [no],
             [$PATH$PATH_SEPARATOR/usr/lib/qt6/bin$PATH_SEPARATOR/usr/local/lib/qt6/bin])
       if test "x$QTPATHS6" = "xno"; then
             AC_MSG_ERROR([qtpaths6 not found. Install Qt6 development tools.])
       fi
       QT_LIBEXEC_DIR=$($QTPATHS6 --qt-query QT_INSTALL_LIBEXECS 2>/dev/null)
       QT_BIN_DIR=$($QTPATHS6 --qt-query QT_INSTALL_BINS 2>/dev/null)

       AC_MSG_CHECKING([for moc])
       if test -n "$QT_LIBEXEC_DIR" -a -x "$QT_LIBEXEC_DIR/moc"; then
             MOC="$QT_LIBEXEC_DIR/moc"
             AC_MSG_RESULT([$MOC])
       else
             AC_MSG_RESULT([no])
             AC_MSG_ERROR([moc not found in $QT_LIBEXEC_DIR])
       fi
       AC_SUBST(MOC)

       AC_MSG_CHECKING([for lrelease])
       if test -n "$QT_BIN_DIR" -a -x "$QT_BIN_DIR/lrelease"; then
             LRELEASE="$QT_BIN_DIR/lrelease"
             AC_MSG_RESULT([$LRELEASE])
       else
             AC_MSG_RESULT([no])
             AC_MSG_ERROR([lrelease not found in $QT_BIN_DIR, please install qt6-tools-linguist or so.])
       fi
       AC_SUBST(LRELEASE)

       AC_MSG_CHECKING([for lupdate])
       if test -n "$QT_BIN_DIR" -a -x "$QT_BIN_DIR/lupdate"; then
             LUPDATE="$QT_BIN_DIR/lupdate"
             AC_MSG_RESULT([$LUPDATE])
       else
             AC_MSG_RESULT([no])
             AC_MSG_WARN([lupdate not found in $QT_BIN_DIR])
       fi
       AC_SUBST(LUPDATE)
])

AM_CONDITIONAL([ENABLE_DEBUG], [test "$ENABLE_DEBUG" = "true"])

mobile_app=
ENABLE_MOBILEAPP=
MOBILEAPP=0
AC_MSG_CHECKING([whether this is a mobile app])
if test "$enable_iosapp" = "yes" -o "$enable_macosapp" = "yes" -o "$enable_windowsapp" = "yes" -o "$enable_androidapp" = "yes" -o "$host_os" = "emscripten" ; then
     AC_MSG_RESULT([yes])
     mobile_app=true;
     MOBILEAPP=1
     ENABLE_MOBILEAPP=true
     AC_DEFINE([ENABLE_CHILDROOTS],0,[Disable systemplate and jails when building CODA.])
     AC_DEFINE_UNQUOTED([MOBILEAPP],[$MOBILEAPP],[Define to 1 if this is a mobileapp (eg. Android) build.])
elif test "$enable_qtapp" = "yes" ; then
     dnl Combined build: the tree stays a normal server, and only the coda-qt
     dnl target overrides MOBILEAPP and ENABLE_CHILDROOTS on its command line.
     AC_MSG_RESULT([no, combined server plus qt app])
else
     AC_DEFINE([ENABLE_CHILDROOTS],1,[Normal server, enable systemplate and jails.])
     AC_DEFINE_UNQUOTED([MOBILEAPP],[$MOBILEAPP],[Define to 1 if this is a mobileapp (eg. Android) build.])
     AC_MSG_RESULT([no])
fi
AC_SUBST(ENABLE_MOBILEAPP)

ENABLE_PYTHON_COMPUTE=0
if test "$enable_python_compute" = "yes" -a "$MOBILEAPP" != "1"; then
    ENABLE_PYTHON_COMPUTE=1
fi
AC_DEFINE_UNQUOTED([ENABLE_PYTHON_COMPUTE],[$ENABLE_PYTHON_COMPUTE],[Whether =PY() formulas are brokered to a Python compute service])
AC_SUBST(ENABLE_PYTHON_COMPUTE)
AM_CONDITIONAL([ENABLE_MOBILEAPP], [test "$ENABLE_MOBILEAPP" = "true"])

ENABLE_SERVER=true
server_msg="enabled"
if test "$enable_server" = "no"; then
    if test "$enable_qtapp" != "yes"; then
        AC_MSG_ERROR([--disable-server is only meaningful together with --enable-qtapp; a server tree has nothing else to build])
    fi
    if test "$LIBFUZZER" = "1"; then
        AC_MSG_ERROR([--disable-server cannot be combined with --enable-fuzzers, the fuzzers exercise the server])
    fi
    ENABLE_SERVER=false
    server_msg="disabled (qt app only)"
elif test "$mobile_app" = "true"; then
    ENABLE_SERVER=false
    server_msg="not applicable (app build)"
fi
if test "$ENABLE_QTAPP" = "true" -a "$ENABLE_SERVER" = "true" -a "$ENABLE_DEBUG" != "true"; then
    AC_MSG_ERROR([--enable-qtapp with the server needs --enable-debug. Building both from one tree is for development. A release build of the Qt app uses --disable-server])
fi
AC_SUBST(ENABLE_SERVER)
AM_CONDITIONAL([ENABLE_SERVER], [test "$ENABLE_SERVER" = "true"])

ENABLE_APP=false
if test "$ENABLE_MOBILEAPP" = "true" -o "$ENABLE_QTAPP" = "true"; then
    ENABLE_APP=true
fi
dnl The tree builds a page that an app loads from file://.
AM_CONDITIONAL([ENABLE_APP], [test "$ENABLE_APP" = "true"])

dnl Debug builds load local documents for testing, and an app opens the user's own files.
ENABLE_LOCAL_FILESYSTEM=0
if test "$ENABLE_DEBUG" = "true" -o "$ENABLE_APP" = "true"; then
    ENABLE_LOCAL_FILESYSTEM=1
fi
AC_DEFINE_UNQUOTED([ENABLE_LOCAL_FILESYSTEM], [$ENABLE_LOCAL_FILESYSTEM],
                   [Whether documents can be loaded from the local file system])

if test "$host_os" = "emscripten" ; then
    ENABLE_EMSCRIPTENAPP=true
fi
AC_SUBST(ENABLE_EMSCRIPTENAPP)

has_simd=no
if test "$mobile_app" != "true"; then
    # Check for SIMD / AVX2 acceleration compile-time goodness
    SIMD_CFLAGS="-mavx2 -O3"
    AC_MSG_CHECKING([whether $CC has AVX2 SIMD support])

    save_CFLAGS=$CFLAGS
    AC_LANG_PUSH([C])
    CFLAGS="$CFLAGS $SIMD_CFLAGS"

    AC_COMPILE_IFELSE([AC_LANG_SOURCE([
        #include <immintrin.h>
        int main () {
            __builtin_cpu_init();
            __m256i vec = _mm256_set1_epi32(0);
            (void)vec;
            return __builtin_cpu_supports ("avx2");
        }])],
        [has_simd=yes],
        [has_simd=no])

    AC_LANG_POP([C])
    CFLAGS=$save_CFLAGS

    AC_MSG_RESULT([${has_simd}])
fi

if test "${has_simd}" = "no" ; then
   SIMD_CFLAGS=
   AC_DEFINE([ENABLE_SIMD],0,[Whether to enable SIMD])
else
   AC_DEFINE([ENABLE_SIMD],1,[Whether to enable SIMD])
fi
AC_SUBST(SIMD_CFLAGS)


has_pfm=no
LIBPFM_LIBS=
if test "$mobile_app" != "true"; then
    AC_MSG_CHECKING([whether we have perf counter support])
    AC_CHECK_LIB(pfm, pfm_initialize, [has_pfm=yes], [has_pfm=no])
    AC_MSG_RESULT([${has_pfm}])
fi

if test "${has_pfm}" = "no" ; then
   AC_DEFINE([ENABLE_PFM],0,[Whether to enable PFM])
else
   AC_DEFINE([ENABLE_PFM],1,[Whether to enable PFM])
   LIBPFM_LIBS="$LIBS -lpfm"
fi
AC_SUBST(LIBPFM_LIBS)

ENABLE_SSL=true
if test "$enable_ssl" != "no" -a "$mobile_app" != "true"; then
   ssl_msg="ssl enabled. cert verification: $SSL_VERIFY"
   ENABLE_SSL=true
   AC_DEFINE([ENABLE_SSL],1,[Whether to enable SSL])
else
   if test "$mobile_app" != "true"; then
     ssl_msg="insecure: ssl disabled"
   else
     ssl_msg="invalid for mobile apps (disabled)"
   fi
   ENABLE_SSL=false
   AC_DEFINE([ENABLE_SSL],0,[Whether to enable SSL])
fi
AM_CONDITIONAL([ENABLE_SSL], [$ENABLE_SSL])
AC_SUBST(ENABLE_SSL)

dnl coolwsd does not link libpam; it dlopen's it on demand for the optional
dnl admin-console PAM auth. Only the header is needed at build time (for the
dnl PAM types); the library is not required and not linked. Only the server
dnl needs it, so a --disable-server qt app tree skips the check.
AS_IF([test "$ENABLE_SERVER" = "true" -a "$host_os" != "emscripten"],
      [AC_CHECK_HEADERS([security/pam_appl.h],
                        [],
                        [AC_MSG_ERROR([header security/pam_appl.h not found, install PAM development package])])])

AC_MSG_CHECKING([whether to build with support public key])
if test "x$with_support_public_key" != "x"; then
    AC_DEFINE([ENABLE_SUPPORT_KEY],1,[Whether to enable support key])

    # generate the public key include
    echo -e "#ifndef INCLUDED_SUPPORT_PUBLIC_KEY_HPP\n#define INCLUDED_SUPPORT_PUBLIC_KEY_HPP\n#include <string>\nconst static std::string SUPPORT_PUBLIC_KEY(" > "${srcdir}/common/support-public-key.hpp"
    sed 's/\(.*\)/"\1\\n"/' "$with_support_public_key" >> "${srcdir}/common/support-public-key.hpp"
    echo -e ");\n#endif" >> "${srcdir}/common/support-public-key.hpp"
    AC_MSG_RESULT([yes])
else
    AC_DEFINE([ENABLE_SUPPORT_KEY],0,[Whether to enable support key])
    rm -f "${srcdir}/common/support-public-key.hpp"
    AC_MSG_RESULT([no])
fi
AC_SUBST(ENABLE_SUPPORT_KEY)

if test "$host_os" != "emscripten"; then
    # PocoNetSSL implements the HTTPS transport, so it is linked only when SSL
    # is enabled.  PocoCrypto provides the RSA used by the WOPI proof key and
    # JWT signing (wsd/Auth.cpp, wsd/ProofKey.cpp), which every server build
    # needs regardless of SSL; the mobile/desktop apps never reference it, so
    # link it for server builds only.  Both must come before the libraries they
    # depend on (PocoNet/PocoUtil/PocoFoundation) for static-link ordering.
    # POCO_LIBS stays out of the global LIBS so Automake does not automatically append it to the
    # dlopen'ed unit-test modules, where a second copy of the static lib would cause ODR violations.
    AS_IF([test "$ENABLE_SSL" = "true"],
          [POCO_LIBS="$POCO_LIBS -lPocoNetSSL${POCO_DEBUG_SUFFIX}"])
    AS_IF([test "$mobile_app" != "true"],
          [POCO_LIBS="$POCO_LIBS -lPocoCrypto${POCO_DEBUG_SUFFIX}"])
    POCO_LIBS="$POCO_LIBS -lPocoNet${POCO_DEBUG_SUFFIX} -lPocoZip${POCO_DEBUG_SUFFIX} -lPocoUtil${POCO_DEBUG_SUFFIX} -lPocoJSON${POCO_DEBUG_SUFFIX} -lPocoXML${POCO_DEBUG_SUFFIX} -lPocoFoundation${POCO_DEBUG_SUFFIX}"
    # The engine builds PocoXML against the engine's expat (unbundled), so the
    # PocoXML archive references expat and we must link it explicitly (after
    # PocoXML for static-link ordering).  It goes in the global LIBS rather than
    # POCO_LIBS so the whole-archive hosts, which pull in all of PocoXML, get it
    # too.  Likewise PocoFoundation is built with --with-system-zlib, so its
    # archive references the system zlib (DeflatingStream's deflate/zError) and
    # needs -lz after it, added the same way; PocoFoundation bundles pcre2, so
    # that needs nothing extra here.
    AS_IF([test -n "$POCOLIB"],
          [LIBS="$LIBS -lexpat $ZLIB_LIBS"])
    # The whole-archive hosts also force-include PocoFoundation's SharedMemory, whose POSIX
    # shm_open/shm_unlink live in librt before glibc 2.34 (and in libc since), so link librt on
    # Linux:
    AS_IF([test -n "$POCOLIB" && test "$(uname -s)" = Linux],
          [LIBS="$LIBS -lrt"])
    # The programs that load the unit-test modules at run time (coolwsd, forkit, and their variants)
    # must provide the whole Poco lib, to cover whatever those dlopen'ed unit-test modules (that
    # can't link against a static Poco lib themselves, to avoid ODR violations) use from it; with
    # the engine's static Poco lib that means whole-archive (a -Wl flag that has to go in the
    # programs' LDFLAGS: POCO_LIBS_WHOLE); with a system/shared Poco one shared copy already has
    # everything, so it just goes in their LDADD (after the objects, where --as-needed keeps it:
    # POCO_LIBS_HOST):
    AS_IF([test -n "$POCOLIB"],
          [poco_whole=
           AS_IF([test "$ENABLE_SSL" = "true"],
                 [poco_whole="$poco_whole,$POCOLIB/libPocoNetSSL${POCO_DEBUG_SUFFIX}.a"])
           AS_IF([test "$mobile_app" != "true"],
                 [poco_whole="$poco_whole,$POCOLIB/libPocoCrypto${POCO_DEBUG_SUFFIX}.a"])
           poco_whole="$poco_whole,$POCOLIB/libPocoNet${POCO_DEBUG_SUFFIX}.a,$POCOLIB/libPocoZip${POCO_DEBUG_SUFFIX}.a,$POCOLIB/libPocoUtil${POCO_DEBUG_SUFFIX}.a,$POCOLIB/libPocoJSON${POCO_DEBUG_SUFFIX}.a,$POCOLIB/libPocoXML${POCO_DEBUG_SUFFIX}.a,$POCOLIB/libPocoFoundation${POCO_DEBUG_SUFFIX}.a"
           POCO_LIBS_WHOLE="-Wl,--whole-archive$poco_whole,--no-whole-archive"],
          [POCO_LIBS_HOST="$POCO_LIBS"])
fi
AC_SUBST([POCO_LIBS])
AC_SUBST([POCO_LIBS_WHOLE])
AC_SUBST([POCO_LIBS_HOST])

# For the fuzzer build, prefer linking Poco statically. The fuzzers are built
# with CFI (-fsanitize=cfi); mixing a CFI-instrumented binary with the
# non-instrumented system libPoco*.so triggers cross-DSO CFI aborts -- e.g.
# Poco::Dynamic::Var::extract()'s downcast to VarHolderImpl<T> aborts because
# the object's vtable lives in libPocoUtil.so, which is not in the executable's
# CFI set. Linking Poco statically puts those vtables in the executable itself,
# so the checks pass. Probe for the static archives via -print-file-name (which
# searches the compiler's own library dirs and the -L${POCOLIB} added above for
# the engine workdir); fall back to the dynamic -lPoco* above when missing.
POCO_FUZZER_STATIC_LIBS=
if test "$LIBFUZZER" = "1" -a "$host_os" != "emscripten"; then
    poco_static_ok=yes
    poco_static_libs=
    poco_static_missing=
    # Diagnostics: these are the inputs that determine what is searched and
    # where. The most common reason a present .a is "not found" is a debug
    # suffix mismatch (looking for libPoco*d.a vs libPoco*.a).
    AC_MSG_NOTICE([static Poco probe: POCO_DEBUG_SUFFIX='${POCO_DEBUG_SUFFIX}' (so archive names are libPoco*${POCO_DEBUG_SUFFIX}.a)])
    AC_MSG_NOTICE([static Poco probe: CXX='${CXX}'])
    AC_MSG_NOTICE([static Poco probe: LDFLAGS='${LDFLAGS}'])
    # Listed in dependency (topological) order -- dependents before their
    # dependencies, PocoFoundation last -- so the static archives resolve in a
    # single linker pass without needing --start-group. Poco's libraries form a
    # DAG, so a topological order always links cleanly. Keep this order.
    for poco_lib in PocoNetSSL PocoNet PocoUtil PocoJSON PocoXML PocoCrypto PocoFoundation; do
        poco_archive_name="lib${poco_lib}${POCO_DEBUG_SUFFIX}.a"
        poco_archive_path=
        poco_how=
        # Ask the compiler for the archive: -print-file-name returns an absolute
        # path when the archive is on its search dirs, else echoes the bare name
        # back.
        poco_print=`$CXX $LDFLAGS -print-file-name=$poco_archive_name 2>/dev/null`
        case "$poco_print" in
            /*)
                if test -f "$poco_print"; then
                    poco_archive_path="$poco_print"
                    poco_how="found via -print-file-name"
                else
                    poco_how="-print-file-name returned '$poco_print' but no such file"
                fi
                ;;
            *)
                poco_how="-print-file-name returned bare name '$poco_print' (not on the compiler's search path)"
                ;;
        esac
        if test -n "$poco_archive_path"; then
            AC_MSG_NOTICE([static Poco probe: $poco_archive_name: $poco_how -> $poco_archive_path])
            poco_static_libs="$poco_static_libs $poco_archive_path"
        else
            AC_MSG_NOTICE([static Poco probe: $poco_archive_name: NOT FOUND ($poco_how)])
            poco_static_ok=no
            poco_static_missing="$poco_archive_name"
            break
        fi
    done
    AC_MSG_CHECKING([whether to link Poco statically into the fuzzers])
    AS_IF([test "$poco_static_ok" = "yes"],
          [POCO_FUZZER_STATIC_LIBS="$poco_static_libs"
           AC_MSG_RESULT([yes])],
          [AC_MSG_RESULT([no; first missing archive: $poco_static_missing -- falling back to dynamic Poco])])
fi
AC_SUBST([POCO_FUZZER_STATIC_LIBS])
AM_CONDITIONAL([HAVE_POCO_STATIC_LIBS], [test -n "$POCO_FUZZER_STATIC_LIBS"])

# libssl backs PocoNetSSL's HTTPS transport, so it is linked only when SSL is
# enabled.  libcrypto resolves PocoCrypto's OpenSSL references and is therefore
# needed by every server build (proof key / JWT) regardless of SSL; it must
# come after both PocoCrypto and libssl for static-link ordering.  The OpenSSL
# search path set up above is not gated on SSL, so libcrypto is found here even
# in --disable-ssl server builds.
AS_IF([test "$ENABLE_SSL" = "true"],
      [LIBS="$LIBS -lssl"])
AS_IF([test "$mobile_app" != "true"],
      [LIBS="$LIBS -lcrypto"])

AS_IF([test "$ENABLE_IOSAPP" != "true" -a "$ENABLE_WINDOWSAPP" != "true" -a "$ENABLE_ANDROIDAPP" != "true" -a "$ENABLE_MACOSAPP" != "true" -a "$host_os" != "emscripten"],
      [AC_CHECK_HEADERS([COKit/COKit.hxx],
                        [],
                        [AC_MSG_ERROR([header COKit/COKit.hxx not found, perhaps you want to use --with-lokit-path])])
       AC_CHECK_HEADERS([Poco/Net/WebSocket.h],
                        [],
                        [AC_MSG_ERROR([header Poco/Net/WebSocket.h not found; build the engine first (POCO is built there) or install a system POCO])])
       if test "$enable_seccomp" != "no" -a `uname -s` = "Linux"; then
           AC_CHECK_HEADERS([linux/seccomp.h],
                            [],
                            [AC_MSG_ERROR([critical security header linux/seccomp.h not found. If kernel on target system does not support SECCOMP, you can use --disable-seccomp, but mind the security consequences.])])
           AC_DEFINE([DISABLE_SECCOMP],0,[Whether to disable SECCOMP])
       else
           AC_DEFINE([DISABLE_SECCOMP],1,[Whether to disable SECCOMP])
       fi

       dnl OpenSSL, like libpng and zstd above: the engine's own copy when it
       dnl built one (there is no openssl.pc to ask pkg-config for then, and a
       dnl packaging container need not have a system OpenSSL at all), the
       dnl system one otherwise.
       AS_IF([test -n "$OPENSSL_ENGINE_LIB"],
             [OPENSSL_CFLAGS="-isystem $OPENSSL_ENGINE_INCLUDE"
              OPENSSL_LIBS="-L$OPENSSL_ENGINE_LIB -lssl -lcrypto"],
             [PKG_CHECK_MODULES([OPENSSL], [openssl])])
       AC_MSG_CHECKING([whether OpenSSL is recent enough])
       AC_COMPILE_IFELSE([AC_LANG_SOURCE([
       #include <openssl/opensslv.h>

       /* OpenSSL 3.0.0 is the current mainline. */
       #if OPENSSL_VERSION_NUMBER < 0x30000000
       #error OpenSSL 3.0.0 or newer is required, override at your own risk
       #endif
       ])],
                         AC_MSG_RESULT([yes]),
                         [AC_MSG_ERROR([OpenSSL is too old. Please use a more recent version.])])

       AC_MSG_CHECKING([POCO version])
       AC_COMPILE_IFELSE([AC_LANG_SOURCE([
       #include <Poco/Version.h>
       #if POCO_VERSION < 0x010C0000
       #error Require Poco 1.12.0 or newer
       #endif
       ])],
                         [AC_MSG_RESULT([OK])],
                         [AC_MSG_ERROR([The POCO version is too old, 1.12.0 or newer required])])

       AC_MSG_CHECKING([POCO bugs])
       AC_COMPILE_IFELSE([AC_LANG_SOURCE([
       #include <Poco/Version.h>
       #if POCO_VERSION >= 0x010D0000 && POCO_VERSION < 0x010D0100
       #error known buggy poco 1.13.0
       #endif
       ])],
                         [AC_MSG_RESULT([OK])],
                         [AC_MSG_RESULT([buggy])
                          poco_known_buggy="yes"])

       # Poco headers from distro packages may need -DPOCO_UNBUNDLED
       # (the actual problem was in 1.13 Poco/XML/ParserEngine.h)
       AC_CHECK_HEADERS([Poco/SAX/SAXParser.h])
       if test "x$ac_cv_header_Poco_SAX_SAXParser_h" != xyes; then
            unset ac_cv_header_Poco_SAX_SAXParser_h
            CXXFLAGS="$CXXFLAGS -DPOCO_UNBUNDLED"
            CPPFLAGS="$CPPFLAGS -DPOCO_UNBUNDLED"
            AC_CHECK_HEADERS([Poco/SAX/SAXParser.h],
                [AC_MSG_RESULT([... with POCO_UNBUNDLED])],
                [AC_MSG_ERROR([header Poco/SAX/SAXParser.h not found; build the engine first (POCO is built there) or install a system POCO])])
       fi

       # If Poco is built with --unbundled, its static archives reference
       # system pcre2 (PocoFoundation), expat (PocoXML) and zlib (PocoZip)
       # instead of bundled copies.  Detect by trying to link with
       # Poco::RegularExpression which needs PCRE2 from PocoFoundation.
       AC_MSG_CHECKING([if we need to link with PCRE2, expat and zlib (unbundled Poco)])
       online_save_LIBS="$LIBS"
       LIBS="$POCO_LIBS $LIBS"
       AC_LINK_IFELSE([AC_LANG_SOURCE([
       #include <Poco/RegularExpression.h>
       int main(int argc, char **argv)
       {
           (void)argc;
           Poco::RegularExpression e("abc.[[def]]");
           Poco::RegularExpression::Match m;
           return e.match(argv[[1]], m);
       }
       ])],
                      [poco_unbundled=no],
                      [poco_unbundled=yes])
       LIBS="$online_save_LIBS"
       AC_MSG_RESULT([$poco_unbundled])
       AS_IF([test "$poco_unbundled" = yes],
             [PKG_CHECK_MODULES([PCRE2], [libpcre2-8])
              LIBS="$LIBS $PCRE2_LIBS -lexpat -lz"])

       ])

dnl Landlock containment, the file-system isolation used when coolwsd runs
dnl without capabilities. The build settles here whether it is compiled in, so
dnl the choice appears in the configure output, and a host that cannot supply
dnl the header stops the build.
AS_IF([test "$enable_landlock" != "no" \
       -a "$ENABLE_IOSAPP" != "true" \
       -a "$ENABLE_WINDOWSAPP" != "true" \
       -a "$ENABLE_ANDROIDAPP" != "true" \
       -a "$ENABLE_MACOSAPP" != "true" \
       -a "$host_os" != "emscripten" \
       -a "`uname -s`" = "Linux"],
      [AC_CHECK_HEADERS([linux/landlock.h],
                        [],
                        [AC_MSG_ERROR([critical security header linux/landlock.h not found. It comes from the kernel headers, linux-libc-dev on Debian and Ubuntu or kernel-headers on RPM distributions, and needs to be version 5.13 or newer. Only the header is needed. The build host does not need a kernel that new. If the target system cannot support landlock, you can use --disable-landlock, but mind the security consequences.])])
       AC_DEFINE([DISABLE_LANDLOCK],0,[Whether to disable Landlock containment])
       landlock_msg="enabled"],
      [AC_DEFINE([DISABLE_LANDLOCK],1,[Whether to disable Landlock containment])
       landlock_msg="disabled"])

AS_IF([test `uname -s` = "Linux" -o `uname -s` = "FreeBSD" -o `uname -s` = "Darwin" -o "$enable_windowsapp" = "yes"],
      # We need npm and node unconditionally only on Linux, both in the normal Online case, and when
      # only building cool for the iOS app. When building the iOS app itself on macOS, this is
      # optional. If node and npm are not available, cool will have to be built on a Linux box.
      # The Windows app builds cool in this tree, so it needs them too.
      [AC_PATH_PROG(NODE, node, no)
       if test "$NODE" = "no"; then
            AC_MSG_ERROR([node required to build cool, but not installed])
       else
           NODE_VER=`node --version | sed 's/^v//' | awk -F. '{ print (($1 * 100) + $2) * 100 + $3;}'`
           if test "$NODE_VER" -lt 200000; then
               AC_MSG_ERROR([This node version is old, upgrade to >= 20.0.0])
           fi
       fi

       if test "$NODE" != "no"; then
           AC_PATH_PROG(NPM, npm, no)
           if test "$NPM" = "no"; then
               AC_MSG_ERROR([npm required to build cool, but not installed])
           else
               NPM_VER=`npm -v | awk -F. '{ print (($1 * 100) + $2) * 100 + $3;}'`
               if test "$NPM_VER" -lt 90000; then
                   AC_MSG_ERROR([This npm version is too old, upgrade to >= 9.0.0])
               fi
           fi
       fi

       if test "$enable_cypress" = "yes"; then
           AC_PATH_PROGS(CHROME, chromium chromium-browser chrome google-chrome brave, no)
           if test "$CHROME" = "no"; then
               AC_MSG_ERROR([chrome or chromium is required to run the JS tests, but not installed])
           fi
       fi

       # A native Windows node lives under "C:\Program Files"; convert to a
       # space-free 8.3 short path so $(NODE)/$(NPM) survive make/shell word
       # splitting. node is node.exe (found through the MSYS .exe magic, which
       # cygpath does not apply), while npm is an extensionless shell script.
       if test "$enable_windowsapp" = "yes" && command -v cygpath >/dev/null 2>&1; then
           test -f "$NODE.exe" && NODE="$NODE.exe"
           NODE=`cygpath -ms "$NODE"`
           NPM=`cygpath -ms "$NPM"`
       fi
       ])

# The app builds link iconv from their own project files, so the probe is for the builds
# that link through this tree.
AS_IF([test `uname -s` = "Darwin" -a "$external_toolchain_app" != "yes"],
      [AC_CHECK_LIB(iconv, iconv_open, [], [AC_MSG_ERROR([No, please install libiconv.])])])

AS_IF([test `uname -s` = "FreeBSD"],
      [LIBS="$LIBS -lexecinfo -lz"])

if test "x${prefix}" = "xNONE"; then
    prefix=/usr/local
fi
eval COOLWSD_CONFIGDIR="${sysconfdir}/${PACKAGE}"
AC_SUBST(COOLWSD_CONFIGDIR)
AC_DEFINE_UNQUOTED([COOLWSD_CONFIGDIR],["$COOLWSD_CONFIGDIR"],[Directory that contains configuration of coolwsd.])

COOLWSD_DATADIR=${datadir}/${PACKAGE}
AC_SUBST(COOLWSD_DATADIR)

COOL_USER_ID="cool"
if test -n "$with_user_id"; then
   COOL_USER_ID="$with_user_id"
fi
AC_DEFINE_UNQUOTED([COOL_USER_ID],["$COOL_USER_ID"],[The user-name which is allowed to run coolwsd and its tools])

AC_CONFIG_LINKS([discovery.xml:discovery.xml])
AC_CONFIG_LINKS([browser/package.json:browser/package.json])
AC_CONFIG_LINKS([browser/.eslintrc:browser/.eslintrc])
AC_CONFIG_LINKS([cypress_test/.eslintrc:cypress_test/.eslintrc])
AC_CONFIG_LINKS([browser/.prettierrc:browser/.prettierrc])
AC_CONFIG_LINKS([cypress_test/package.json:cypress_test/package.json])
AC_CONFIG_COMMANDS_PRE([
if test "$srcdir" != '.'; then
   dst_dirs="cypress_test/plugins cypress_test/eslint_plugin cypress_test/data browser/node_shrinkpack"
   src_dir=
   for dst_dir in $dst_dirs
   do
       dirname=`dirname -- "$dst_dir"`
       mkdir -p $dirname ||
             as_fn_error $? "cannot create directory $dirname"

       rm -rf "$dst_dir"
       case $srcdir in
         /*)
           src_dir=$srcdir/$dst_dir
           ;;
         *)
           if test "$dirname" = .; then
             src_dir=$srcdir/$dst_dir
           else
             src_dir=$(printf %s "$dirname" | sed -e 's|[[^/]]*|..|g')/$srcdir/$dst_dir
           fi
           ;;
       esac
       echo "linking $src_dir to $dst_dir"
       ln -s "$src_dir" "$dst_dir" 2>/dev/null ||
          ln "$src_dir" "$dst_dir" 2>/dev/null ||
             cp -pR "$srcdir/$dst_dir" "$dst_dir" ||
                as_fn_error $? "cannot link or copy $src_dir to $dst_dir"
   done
fi])

APP_BRANDING_DIR=
APP_BRANDING_SUFFIX=
APP_HAS_BRANDING="false"
if test "$with_app_branding" != no -a -d "$with_app_branding"; then
    APP_BRANDING_DIR="$with_app_branding"
    APP_BRANDING_SUFFIX=_brand
    APP_HAS_BRANDING="true"
fi

if test "$with_app_branding_suffix" != no -a -n "$with_app_branding_suffix"; then
    APP_BRANDING_SUFFIX="$with_app_branding_suffix"
fi

AC_SUBST(APP_BRANDING_DIR)
AC_SUBST(APP_BRANDING_SUFFIX)
AC_SUBST(APP_HAS_BRANDING)
AM_CONDITIONAL([APP_HAS_BRANDING], [test "$APP_HAS_BRANDING" = "true"])

# The theme from browser/branding. BRANDING_THEME is what browser/dist gets; when the
# server and the qt app are built from the same tree, the server page is CODE and the
# app page loads its own script, branding-app.js, generated from the CODA theme. The
# apps are Collabora Office in release builds too, so every build without the server
# gets the theme by default; the iOS app bundles it from ios/Mobile/Branding. A release
# build of the server stays unbranded, the brand packages carry its theme.
AC_MSG_CHECKING([for the theme from browser/branding])
BRANDING_THEME=
BRANDING_APP_JS=false
case "$enable_branding" in
    no)
        ;;
    yes|"")
        branding_default=false
        if test "$enable_branding" = yes; then
            branding_default=true
        elif test "$APP_HAS_BRANDING" != true -a "$host_os" != emscripten; then
            if test "$ENABLE_DEBUG" = true -o "$ENABLE_SERVER" != true; then
                branding_default=true
            fi
        fi
        if test "$branding_default" = true; then
            if test "$enable_macosapp" = yes -o "$enable_windowsapp" = yes -o \
                    "$enable_androidapp" = yes -o "$enable_iosapp" = yes -o \
                    \( "$enable_qtapp" = yes -a "$ENABLE_SERVER" != true \); then
                BRANDING_THEME=CODA
            else
                BRANDING_THEME=CODE
            fi
        fi
        ;;
    CO-theme|CODE|CODA)
        BRANDING_THEME="$enable_branding"
        ;;
    *)
        AC_MSG_ERROR([unknown theme "$enable_branding" for --enable-branding, use CO-theme, CODE or CODA])
        ;;
esac
branding_msg="${BRANDING_THEME:-none}"
if test -n "$BRANDING_THEME" -a "$enable_qtapp" = yes -a "$ENABLE_SERVER" = true; then
    BRANDING_APP_JS=true
    branding_msg="$BRANDING_THEME (server), CODA (qt app)"
fi
AC_MSG_RESULT([$branding_msg])
AC_SUBST(BRANDING_THEME)
AC_SUBST(BRANDING_APP_JS)
AM_CONDITIONAL([ENABLE_BRANDING], [test -n "$BRANDING_THEME"])
AM_CONDITIONAL([ENABLE_BRANDING_APP_JS], [test "$BRANDING_APP_JS" = true])

APP_IC_LAUNCHER="ic_launcher$APP_BRANDING_SUFFIX"
AC_SUBST(APP_IC_LAUNCHER)

APP_GOOGLE_PLAY="false"
if test "$enable_android_google_play" = "yes"; then
    APP_GOOGLE_PLAY="true"
fi
AC_SUBST(APP_GOOGLE_PLAY)

AS_IF([test "$ENABLE_IOSAPP" = "true"],
      [
       if test `uname -s` = "Darwin"; then
          IOSAPP_FONTS=''
          mkdir -p ios/Mobile/Fonts
          if test "$with_iosapp_fonts" != no -a -d "$with_iosapp_fonts"; then
              AC_MSG_NOTICE([copying fonts to be bundled])
              IOSAPP_FONTS=`find "$with_iosapp_fonts" -type f |
                            while read fname; do
                               cp "$fname" ios/Mobile/Fonts
                               echo '<string>Fonts/'$(basename $fname)'</string>'
                            done`
          fi
          # Advertise the languages which engine was built with and which also
          # have a UI translation for the iOS app. Lets us use the standard languages
          # list in distro-configs/Langs.conf without having to keep the iOS list up
          # to date
          iosapp_langs=$(sed -n 's/^WITH_LANG_LIST=//p' "$LOBUILDDIR/config_host_lang.mk")
          test -n "$iosapp_langs" || iosapp_langs="en-US"
          IOSAPP_CFBUNDLELOCALIZATIONS=$(
              seen=" "
              sep=""
              for lang in $iosapp_langs; do
                  out=$(echo "$lang" | tr '_' '-')
                  po=$(echo "$lang" | tr '-' '_')
                  # Apple's language IDs have no variant subtag of 5 to 8 characters, such as
                  # valencia in ca-valencia, so such a language falls back to its base language.
                  if echo "$out" | tr '-' '\n' | awk 'NR > 1 && length >= 5 { v = 1 } END { exit !v }'; then
                      continue
                  fi
                  if test "$out" = "en-US" \
                     || test -f "$srcdir/browser/po/ui-$po.po" \
                     || test -f "$srcdir/browser/po/help-$po.po"; then
                      # If you're not used to old versions of bash, the leading parens in the case statement
                      # might look wrong to you here... it seems that old versions of bash (including some versions
                      # used internally) parse the unmatched parens incorrectly inside the $(). To fix this, we can
                      # match the parens - which I learned today is valid case syntax. The more you know!
                      case "$seen" in
                          (*" $out "*) ;;
                          (*) seen="$seen$out "
                             if test -z "$sep"; then
                                 printf '<string>%s</string>' "$out"
                                 sep=set
                             else
                                 printf '\n\t\t<string>%s</string>' "$out"
                             fi ;;
                      esac
                  fi
              done)
          rm -rf ios/Mobile/Branding
          mkdir ios/Mobile/Branding
          if test -n "$APP_BRANDING_DIR" ; then
              AC_MSG_NOTICE([copying branding files])
              mkdir -p ios/Mobile/Branding
              (cd "$APP_BRANDING_DIR" && tar cf - .) | (cd ios/Mobile/Branding && tar xf -)
          elif test -z "$BRANDING_THEME"; then
              # A Branding/branding.css file must exist, it is
              # referenced unconditionally in cool.html in the
              # iOS app. With a theme, make generates it.
              touch ios/Mobile/Branding/branding.css
          fi
       fi
      ])
AC_SUBST(IOSAPP_FONTS)
AC_SUBST(IOSAPP_CFBUNDLELOCALIZATIONS)
AM_SUBST_NOTMAKE(IOSAPP_CFBUNDLELOCALIZATIONS)

# TODO MACOSAPP_FONTS?

AC_CHECK_FUNCS(ppoll)
AC_CHECK_FUNCS([memrchr])
AC_CHECK_FUNCS([pipe2])

ENABLE_CYPRESS=false
if test "$enable_cypress" = "yes"; then
   cypress_msg="cypress is enabled"
   ENABLE_CYPRESS=true
else
   cypress_msg="cypress is disabled"
   ENABLE_CYPRESS=false
fi
AM_CONDITIONAL([ENABLE_CYPRESS], [$ENABLE_CYPRESS])

ENABLE_TESTS=true
if test "$enable_tests" = "no"; then
    ENABLE_TESTS=false
else
    ENABLE_TESTS=true
fi
AM_CONDITIONAL([ENABLE_TESTS], [$ENABLE_TESTS])


AC_MSG_CHECKING([for URL of online help])
if test -n "$with_help_url" -a "$with_help_url" != "no"; then
    HELP_URL="$with_help_url"
    AC_MSG_RESULT([custom: $HELP_URL])
else
    HELP_URL=
    AC_MSG_RESULT([none, help buttons are disabled])
fi
AC_SUBST(HELP_URL)
AC_DEFINE_UNQUOTED([HELP_URL],["$HELP_URL"],[Default value of help root URL])

AC_MSG_CHECKING([for allowed languages for Writing Aids])
if test -n "$with_dictionaries" -a "$with_dictionaries" != "no"; then
    ALLOWED_LANGUAGES="$with_dictionaries"
else
    ALLOWED_LANGUAGES="de_DE en_GB en_US es_ES fr_FR it nl pt_BR pt_PT ru"
fi
AC_MSG_RESULT([$ALLOWED_LANGUAGES])
AC_SUBST(ALLOWED_LANGUAGES)

AC_MSG_CHECKING([whether to turn warnings to errors])
if test -z "$enable_werror" -o "$enable_werror" = "yes"; then
    AC_MSG_RESULT([yes])
    CXXFLAGS="$CXXFLAGS -Werror"
    CFLAGS="$CFLAGS -Werror"
else
    AC_MSG_RESULT([no])
fi

# The unit tests in test/ compile with their own C++ flags. The optimizer is most of the compile
# time of a test file, because every assertion macro expands to several stream expressions, so
# the tests build at -O0 whatever level the rest of the tree uses. The production code they link
# comes from the gbuild libraries and keeps the configured level. _FORTIFY_SOURCE needs
# optimization, so its define goes too. The fuzzer build keeps the full CXXFLAGS. This runs after
# the last change to CXXFLAGS above, so the tests see every other flag the tree gets.
AC_ARG_VAR([TEST_CXXFLAGS],
    [C++ compiler flags for the unit tests in test/, in place of CXXFLAGS. The default is CXXFLAGS without its -O level and _FORTIFY_SOURCE define, plus -O0])
AC_MSG_CHECKING([the C++ compiler flags for the unit tests])
if test -z "$TEST_CXXFLAGS"; then
    if test "$LIBFUZZER" = "1"; then
        TEST_CXXFLAGS="$CXXFLAGS"
    else
        TEST_CXXFLAGS=
        for flag in $CXXFLAGS; do
            case $flag in
                -O*|-D_FORTIFY_SOURCE=*|-Wp,-D_FORTIFY_SOURCE=*) ;;
                *) TEST_CXXFLAGS="$TEST_CXXFLAGS $flag" ;;
            esac
        done
        TEST_CXXFLAGS="${TEST_CXXFLAGS# } -O0"
    fi
fi
AC_MSG_RESULT([$TEST_CXXFLAGS])

AS_IF([test "$enable_feature_lock" = "yes"],
      [AC_DEFINE([ENABLE_FEATURE_LOCK],1,[Whether to compile and enable feature locking])],
      [AC_DEFINE([ENABLE_FEATURE_LOCK],0,[Whether to compile and enable feature locking])])

LOCKED_COMMANDS=
if test "$enable_feature_lock" = "yes"; then
    LOCKED_COMMANDS=".uno:DataDataPilotRun .uno:RecalcPivotTable \
.uno:DeletePivotTable .uno:SamplingDialog .uno:DescriptiveStatisticsDialog \
.uno:AnalysisOfVarianceDialog .uno:CorrelationDialog .uno:CovarianceDialog \
.uno:ExponentialSmoothingDialog .uno:MovingAverageDialog .uno:RegressionDialog \
.uno:TTestDialog .uno:FTestDialog .uno:ZTestDialog .uno:ChiSquareTestDialog \
.uno:FourierAnalysisDialog .uno:Validation .uno:DataFilterSpecialFilter \
.uno:TrackChanges .uno:AcceptTrackedChanges .uno:InsertReferenceField \
.uno:Watermark .uno:InsertIndexesEntry \
.uno:InsertMultiIndex .uno:SlideMasterPage exportepub downloadas-rtf masterslidebutton"
fi
AC_DEFINE_UNQUOTED([LOCKED_COMMANDS],["$LOCKED_COMMANDS"],[Default value of feature_lock.locked_commands])
AC_SUBST(LOCKED_COMMANDS)

UNLOCK_TITLE=
if test "$enable_feature_lock" = "yes"; then
    UNLOCK_TITLE="Unlock your potential"
fi
AC_DEFINE_UNQUOTED([UNLOCK_TITLE],["$UNLOCK_TITLE"],[Default value of feature_lock.unlock_title])
AC_SUBST(UNLOCK_TITLE)

UNLOCK_LINK=
if test "$enable_feature_lock" = "yes"; then
    UNLOCK_LINK="https://www.collaboraoffice.com/subscriptions/"
fi
AC_DEFINE_UNQUOTED([UNLOCK_LINK],["$UNLOCK_LINK"],[Default value of feature_lock.unlock_link])
AC_SUBST(UNLOCK_LINK)

UNLOCK_DESCRIPTION=
if test "$enable_feature_lock" = "yes"; then
    UNLOCK_DESCRIPTION="Head over to the details page and discover all the features:"
fi
AC_DEFINE_UNQUOTED([UNLOCK_DESCRIPTION],["$UNLOCK_DESCRIPTION"],[Default value of feature_lock.unlock_description])
AC_SUBST(UNLOCK_DESCRIPTION)

WRITER_UNLOCK_HIGHLIGHTS=
if test "$enable_feature_lock" = "yes"; then
    WRITER_UNLOCK_HIGHLIGHTS="Review and write with ease"
fi
AC_DEFINE_UNQUOTED([WRITER_UNLOCK_HIGHLIGHTS],["$WRITER_UNLOCK_HIGHLIGHTS"],[Default value of feature_lock.writer_unlock_highlights])
AC_SUBST(WRITER_UNLOCK_HIGHLIGHTS)

CALC_UNLOCK_HIGHLIGHTS=
if test "$enable_feature_lock" = "yes"; then
    CALC_UNLOCK_HIGHLIGHTS="Get a better picture of your data"
fi
AC_DEFINE_UNQUOTED([CALC_UNLOCK_HIGHLIGHTS],["$CALC_UNLOCK_HIGHLIGHTS"],[Default value of feature_lock.calc_unlock_highlights])
AC_SUBST(CALC_UNLOCK_HIGHLIGHTS)

IMPRESS_UNLOCK_HIGHLIGHTS=
if test "$enable_feature_lock" = "yes"; then
    IMPRESS_UNLOCK_HIGHLIGHTS="Nail your next presentation"
fi
AC_DEFINE_UNQUOTED([IMPRESS_UNLOCK_HIGHLIGHTS],["$IMPRESS_UNLOCK_HIGHLIGHTS"],[Default value of feature_lock.impress_unlock_highlights])
AC_SUBST(IMPRESS_UNLOCK_HIGHLIGHTS)

DRAW_UNLOCK_HIGHLIGHTS=
if test "$enable_feature_lock" = "yes"; then
    DRAW_UNLOCK_HIGHLIGHTS="Draw and get organized"
fi
AC_DEFINE_UNQUOTED([DRAW_UNLOCK_HIGHLIGHTS],["$DRAW_UNLOCK_HIGHLIGHTS"],[Default value of feature_lock.draw_unlock_highlights])
AC_SUBST(DRAW_UNLOCK_HIGHLIGHTS)

LOCK_CONFIGURATION=
if test "$enable_feature_lock" = "yes"; then
    LOCK_CONFIGURATION="<feature_lock desc=\"Feature lock settings\">
        <locked_hosts desc=\"Allow/deny feature-locked hosts. When allowed, the below host specification overrides the CheckFileInfo response.\" allow=\"false\">
            <fallback desc=\"What to do if the given host is not covered by any rule in locked_hosts\" read_only=\"true\" disabled_commands=\"true\"/>
            <host desc=\"Regex pattern of hostname to set as full-featured or locked.\" read_only=\"false\" disabled_commands=\"false\">localhost</host>
            <host desc=\"Regex pattern of hostname to set as full-featured or locked.\" read_only=\"false\" disabled_commands=\"false\">10\\.[0-9]{1,3}\\.[0-9]{1,3}\\.[0-9]{1,3}</host>
            <host desc=\"Regex pattern of hostname to set as full-featured or locked.\" read_only=\"false\" disabled_commands=\"false\">172\\.3[01]\\.[0-9]{1,3}\\.[0-9]{1,3}</host>
        </locked_hosts>
        <is_lock_readonly desc=\"Give locked users read only access to the documents. If this is set to true it will make all the locked_host readonly who has disabled_commands set to true\" type=\"bool\" default=\"false\">false</is_lock_readonly>
        <locked_commands desc=\"List of commands to lock the functionality\" default=\"$LOCKED_COMMANDS\">$LOCKED_COMMANDS</locked_commands>
        <unlock_title desc=\"Title to show user when prompting the unlock popup\" default=\"$UNLOCK_TITLE\">$UNLOCK_TITLE</unlock_title>
        <unlock_link desc=\"Link from where user can unlock the features\" default=\"$UNLOCK_LINK\">$UNLOCK_LINK</unlock_link>
        <unlock_description desc=\"Description about unlocking features\" default=\"$UNLOCK_DESCRIPTION\">$UNLOCK_DESCRIPTION</unlock_description>
        <unlock_image desc=\"URL of image shown when unlock dialog get displayed\" default=\"\"></unlock_image>
        <writer_unlock_highlights desc=\"Short note about Writer benefits of unlocking\" default=\"$WRITER_UNLOCK_HIGHLIGHTS\">$WRITER_UNLOCK_HIGHLIGHTS</writer_unlock_highlights>
        <calc_unlock_highlights desc=\"Short note about Calc benefits of unlocking\" default=\"$CALC_UNLOCK_HIGHLIGHTS\">$CALC_UNLOCK_HIGHLIGHTS</calc_unlock_highlights>
        <impress_unlock_highlights desc=\"Short note about Impress benefits of unlocking\" default=\"$IMPRESS_UNLOCK_HIGHLIGHTS\">$IMPRESS_UNLOCK_HIGHLIGHTS</impress_unlock_highlights>
        <draw_unlock_highlights desc=\"Short note about Draw benefits of unlocking\" default=\"$DRAW_UNLOCK_HIGHLIGHTS\">$DRAW_UNLOCK_HIGHLIGHTS</draw_unlock_highlights>

        <translations>
            <!-- Example to add german language for feature lock dialog -->
            <!--
            <language name=\"de\">
                <unlock_title desc=\"Title to show user when prompting the unlock popup\" default=\"Entfesseln Sie Ihr Potenzial\">Entfesseln Sie Ihr Potenzial</unlock_title>
                <unlock_description desc=\"Description about unlocking features\" default=\"Gehen Sie zur Detailseite und entdecken Sie alle Funktionen:\">Gehen Sie zur Detailseite und entdecken Sie alle Funktionen:</unlock_description>
                <writer_unlock_highlights desc=\"Short note about Writer benefits of unlocking\" default=\"Überprüfen und schreiben Sie mit Leichtigkeit\">Überprüfen und schreiben Sie mit Leichtigkeit</writer_unlock_highlights>
                <calc_unlock_highlights desc=\"Short note about Calc benefits of unlocking\" default=\"Machen Sie sich ein besseres Bild von Ihren Daten\">Machen Sie sich ein besseres Bild von Ihren Daten</calc_unlock_highlights>
                <impress_unlock_highlights desc=\"Short note about Impress benefits of unlocking\" default=\"Bringen Sie Ihre nächste Präsentation auf den Punkt\">Bringen Sie Ihre nächste Präsentation auf den Punkt</impress_unlock_highlights>
                <draw_unlock_highlights desc=\"Short note about Draw benefits of unlocking\" default=\"Zeichne und organisiere dich\">Zeichne und organisiere dich</draw_unlock_highlights>
            </language>
            -->
        </translations>
    </feature_lock>"
fi

AC_SUBST(LOCK_CONFIGURATION)
AM_SUBST_NOTMAKE(LOCK_CONFIGURATION)

UNLOCK_LINK_PER_HOST=
if test "$enable_feature_lock" = "yes"; then
    UNLOCK_LINK_PER_HOST="<unlock_link desc=\"Link from where user can unlock the features, which will get mapped with alias_group. According to hostname coolwsd will set the unlock link for feature unlock dialog. If not specified it will fallback to feature_lock.unlock_link entry\" default=\"\"></unlock_link>"
fi

AC_SUBST(UNLOCK_LINK_PER_HOST)
AM_SUBST_NOTMAKE(UNLOCK_LINK_PER_HOST)

AS_IF([test "$enable_feature_restriction" = "yes"],
    [AC_DEFINE([ENABLE_FEATURE_RESTRICTION],1,[Whether to compile and enable feature restrictions])],
    [AC_DEFINE([ENABLE_FEATURE_RESTRICTION],0,[Whether to compile and enable feature restrictions])])

FEATURE_RESTRICTION_CONFIGURATION=
if test "$enable_feature_restriction" = "yes"; then
    FEATURE_RESTRICTION_CONFIGURATION="<restricted_commands dec=\"List of uno commands to be disabled\"></restricted_commands>"
fi

AC_SUBST(FEATURE_RESTRICTION_CONFIGURATION)
AM_SUBST_NOTMAKE(FEATURE_RESTRICTION_CONFIGURATION)

AC_CONFIG_FILES([Makefile
                 cypress_test/Makefile
                 cypress_test/fontconfig/cypress-fonts.conf
                 fuzzer/Makefile
                 macos/Makefile
                 qt/Makefile
                 qt/run-from-build
                 wasm/Makefile
                 test/Makefile
                 browser/Makefile
                 browser/integration_tests/Makefile
                 browser/images/Makefile
                 browser/l10n/Makefile
                 browser/npm-shrinkwrap.json
                 coolwsd.spec
                 coolwsd.xml
                 debian/coolwsd.postinst])

# maintain config.h.in and config_version.h.in manually
# config.h.in is for configurable variables that are stable if configure parameters are unchanged
if test "$enable_iosapp" != "yes" -a "$enable_windowsapp" != "yes"; then
    AC_CONFIG_HEADERS([config.h])
fi

# config_version.h.in is for version/hash related variables
AC_CONFIG_HEADERS([config_version.h])

if test "$enable_iosapp" = "yes"; then
    AC_CONFIG_FILES([ios/config.h
                 ios/FakeQuickLook/Info.plist
                 ios/Mobile/Config.xcconfig
                 ios/Mobile/Info.plist
                 ios/Mobile/Resources/Settings.bundle/Root.plist])
fi

if test `uname -s` = "Darwin"; then
    # Homebrew uses different paths on Intel and Apple Silicon macOS.
    # Having a separate /opt/homebrew makes more sense, but I guess
    # backward compatibility keeps it as /usr/local on Intel Macs.
    if test `uname -m` = "x86_64"; then
        HOMEBREW_PATH=/usr/local
    else
        HOMEBREW_PATH=/opt/homebrew
    fi
    AC_SUBST(HOMEBREW_PATH)
    AC_CONFIG_FILES([macos/coda/Config.xcconfig
                     macos/coda/coda.xcodeproj/xcshareddata/xcschemes/coda.xcscheme
                     macos/coolwsd/gmake-wrapper.sh],
                    [chmod +x macos/coolwsd/gmake-wrapper.sh])
fi

if test "$enable_windowsapp" = "yes"; then
    # Don't use AC_CONFIG_HEADERS for windows/coda/config.h because we
    # don't want to set random stuff that the configure script thinks
    # it has detected, as that is very misleading because it is run on
    # WSL. Ideally we shouldn't need to run the configure script when
    # building CODA-W at all. Later.

    # The engine's configure builds a directory whose clang-cl.exe is really
    # ccache and records it as MSBUILD_CCACHE in its config_host.mk, already as
    # a native Windows path. Read it from there. A search here would run on WSL
    # and could turn up a Linux ccache that native msbuild cannot start, and an
    # engine that found no usable ccache leaves the value empty, which is the
    # same answer the app needs.
    CODA_CCACHE=
    CODA_CCACHE_DIR=
    AC_MSG_CHECKING([for the engine's ccache directory])
    if test -f "$LOBUILDDIR/config_host.mk"; then
        CODA_CCACHE=`sed -n 's/^MSBUILD_CCACHE = //p' "$LOBUILDDIR/config_host.mk"`
        CODA_CCACHE_DIR=`sed -n 's/^MSBUILD_CCACHE_DIR = //p' "$LOBUILDDIR/config_host.mk"`
    fi
    if test -n "$CODA_CCACHE"; then
        AC_MSG_RESULT([$CODA_CCACHE])
    else
        AC_MSG_RESULT([none, the app compiles with the stock clang-cl])
    fi
    AC_SUBST([CODA_CCACHE])
    AC_SUBST([CODA_CCACHE_DIR])

    AC_CONFIG_FILES([windows/coda/config.h
                     windows/coda/config.props])
fi

if test "$enable_androidapp" = "yes"; then
    AC_CONFIG_FILES([
                 $srcdir/android/variables.gradle:android/variables.gradle.in
                 $srcdir/android/app/appSettings.gradle:android/app/appSettings.gradle.in
                 $srcdir/android/lib/libSettings.gradle:android/lib/libSettings.gradle.in
                 $srcdir/android/lib/src/main/cpp/CMakeLists.txt:android/lib/src/main/cpp/CMakeLists.txt.in])
fi

AC_CONFIG_FILES([test/run_unit.sh],[chmod +x test/run_unit.sh])
AC_CONFIG_FILES([test/run_unit_standalone.sh],[chmod +x test/run_unit_standalone.sh])
AC_CONFIG_FILES([jsstress],[chmod +x jsstress])

dnl !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
dnl Set plugins.so in CPPFLAGS as the last thing - not to interfere with other checks
dnl (i.e., don't run configure-tests with the plugins enabled).  Must still precede
dnl AC_OUTPUT, as anything mutating CPPFLAGS after AC_OUTPUT does not end up in the
dnl generated Makefile's CPPFLAGS substitution.
dnl !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

# need this after the other stuff that uses the compiler because we don't want to run configure-tests with the plugins enabled
AS_IF([test -n "$with_compiler_plugins"],
      [CPPFLAGS="$CPPFLAGS -Xclang -load -Xclang ${with_compiler_plugins}/compilerplugins/obj/plugin.so -Xclang -add-plugin -Xclang loplugin -Xclang -plugin-arg-loplugin -Xclang --cool-base-path=\${abs_top_srcdir}"])

# Clang plugin.
AC_MSG_CHECKING([whether to build a clang plugin])
if test "$enable_coplugin" = "yes"; then
    AC_MSG_RESULT([yes])
    CPPFLAGS="$CPPFLAGS -Xclang -load -Xclang \${abs_top_srcdir}/clang/plugin.so -Xclang -add-plugin -Xclang coplugin"
else
    AC_MSG_RESULT([no])
fi

IOSAPP_ICON_NAME=$with_iosapp_appicon

AS_IF([test "$ENABLE_IOSAPP" = "true"],
      [
       if test `uname -s` = "Darwin"; then
          # Sadly I can't figure out any better way to avoid having to
          # edit the Xcode project file manually. Create symlinks to the
          # CollaboraOffice core source and build trees, and to the Poco
          # installation.

          AC_MSG_NOTICE([creating symbolic links for the Xcode project to use])

          if test -L lobuilddir-symlink; then
             rm -f lobuilddir-symlink
          elif test -f lobuilddir-symlink; then
             AC_MSG_ERROR([lobuilddir-symlink exists and is not a symbolic link])
          fi
          ln -s "$LOBUILDDIR" lobuilddir-symlink

          if test -L pocoinclude-symlink; then
             rm -f pocoinclude-symlink
          elif test -f pocoinclude-symlink; then
             AC_MSG_ERROR([pocoinclude-symlink exists and is not a symbolic link])
          fi
          ln -s "$POCOINCLUDE" pocoinclude-symlink

          if test -L pocolib-symlink; then
             rm -f pocolib-symlink
          elif test -f pocolib-symlink; then
             AC_MSG_ERROR([pocolib-symlink exists and is not a symbolic link])
          fi
          ln -s "$POCOLIB" pocolib-symlink

          if test -L zstdinclude-symlink; then
             rm -f zstdinclude-symlink
          elif test -f zstdinclude-symlink; then
             AC_MSG_ERROR([zstdinclude-symlink exists and is not a symbolic link])
          fi
          ln -s "$ZSTDINCLUDE" zstdinclude-symlink

          if test -L zstdlib-symlink; then
             rm -f zstdlib-symlink
          elif test -f zstdlib-symlink; then
             AC_MSG_ERROR([zstdlib-symlink exists and is not a symbolic link])
          fi
          ln -s "$ZSTDLIB" zstdlib-symlink

          eval `grep 'export ICU_MAJOR=' "$LOBUILDDIR/config_host.mk"`
          if test -L ICU.dat; then
             rm -f ICU.dat
          elif test -f ICU.dat; then
             AC_MSG_ERROR([ICU.dat exists and is not a symbolic link])
          fi
          ln -s "$LOBUILDDIR/workdir/CustomTarget/ios/resources/icudt${ICU_MAJOR}l.dat" ICU.dat

          # The app links the static libraries of the engine, which hold one architecture, for
          # either the device or the Simulator. Xcode builds two architectures for the Simulator
          # by default, so name the one that the engine has.
          AC_MSG_CHECKING([what the engine is built for])
          case `sed -n 's/^export CPUNAME=//p' "$LOBUILDDIR/config_host.mk"` in
          AARCH64) IOSAPP_ARCHS=arm64 ;;
          X86_64) IOSAPP_ARCHS=x86_64 ;;
          esac
          if grep -q '^export ENABLE_IOS_SIMULATOR=TRUE' "$LOBUILDDIR/config_host.mk"; then
             AC_MSG_RESULT([the iOS Simulator, $IOSAPP_ARCHS])
          else
             AC_MSG_RESULT([an iOS device, $IOSAPP_ARCHS])
          fi

          AC_MSG_CHECKING([for iOS app icon])
          rm -rf ios/Mobile/Assets.xcassets/AppIcon.appiconset
          rm -rf ios/Mobile/AppIcon.icon
          if test "${with_iosapp_appicon%%".appiconset"}" != "$with_iosapp_appicon"; then
             # Sadly Xcode doesn't like it if AppIcon.appiconset is a
             # symlink, so make it a directory of symlinks to the actual png
             # and json files.
             mkdir ios/Mobile/Assets.xcassets/AppIcon.appiconset
             ln -s "$with_iosapp_appicon"/* ios/Mobile/Assets.xcassets/AppIcon.appiconset
             IOSAPP_EXCLUDED_SOURCE_FILE_NAMES="$IOSAPP_EXCLUDED_SOURCE_FILE_NAMES AppIcon.icon"
             IOSAPP_ICON_NAME="AppIcon"
             AC_MSG_RESULT([appiconset $with_iosapp_appicon to copy])
          elif test "${with_iosapp_appicon%%".icon"}" != "$with_iosapp_appicon"; then
             # .icon files are even stricter - they can't contain symlinks so we need to copy the directory over
             # luckily the format is such that we don't have to copy lots of different sizes of icon at least
             cp -r "$with_iosapp_appicon" ios/Mobile/AppIcon.icon
             IOSAPP_ICON_NAME="AppIcon"
             AC_MSG_RESULT([icon $with_iosapp_appicon to copy])
          else
             AC_MSG_RESULT([${with_iosapp_appicon:-default} embedded icon])
          fi

          rm -rf ios/Mobile/Assets.xcassets/*_launch.imageset
          for name in ${IOSAPP_ICON_NAME:-AppIcon_snapshot AppIcon_release}; do
             if test -d ios/Mobile/$name.icon; then
                launch_icon=ios/Mobile/$name.icon
             elif test -d ios/Mobile/Assets.xcassets/$name.appiconset; then
                launch_icon=ios/Mobile/Assets.xcassets/$name.appiconset
             fi
             $PYTHON ios/make_launch_image.py $launch_icon ios/Mobile/Assets.xcassets/${name}_launch.imageset ||
                AC_MSG_ERROR([could not draw the launch screen from $launch_icon])
          done

          # The thumbnail extension draws the document icons of the icon theme. A custom icon
          # theme supplies the icon when it has the file. The stock image is linked otherwise.
          for icon in x-office-document x-office-spreadsheet x-office-presentation \
                      x-office-drawing; do
             imageset=ios/DocumentThumbnail/Assets.xcassets/$icon.imageset
             if test -L $imageset/$icon.svg; then
                rm -f $imageset/$icon.svg
             elif test -f $imageset/$icon.svg; then
                AC_MSG_ERROR([$imageset/$icon.svg exists and is not a symbolic link])
             fi
             if test -n "$CUSTOM_ICONS_DIRECTORY" -a -f "$CUSTOM_ICONS_DIRECTORY/$icon.svg"; then
                ln -s "$CUSTOM_ICONS_DIRECTORY/$icon.svg" $imageset/$icon.svg
             else
                ln -s ../../../../browser/images/$icon.svg $imageset/$icon.svg
             fi
          done
       fi
      ],
      [
      ])

AC_SUBST(IOSAPP_ICON_NAME)

AC_OUTPUT

AC_LANG_POP

echo "
Configuration:
    LOKit path                ${lokit_msg}
    LO path                   $LO_PATH
    LO integration tests      ${lo_msg}
    Server (coolwsd)          $server_msg
    SSL support               $ssl_msg
    Landlock containment      $landlock_msg
    Debug & low security      $debug_msg
    Experimental features     $experimental_msg
    Test assertion logging    $log_asserts_msg
    Uglification and bundling $bundle_msg
    Anonymization             $anonym_msg
    Browsersync               $browsersync_msg
    Theme (browser/branding)  $branding_msg
    cypress                   $cypress_msg
    C++ compiler flags        $CXXFLAGS
    Code-Coverage             $coverage_msg

    \$ make # to compile"
if test -n "$with_lo_path" -a "$ENABLE_SERVER" = "true"; then
echo "    \$ make run # to start coolwsd
    \$ make sync-writer|calc|impress # to start browsersync with specified app
"
fi
if test -n "$poco_known_buggy"; then
    AC_MSG_WARN([Your version of POCO has known bugs: see dev-notes/dependency-issues.md])
fi

# Remove emconfigure artifacts that Autoconf fails to remove by itself:
rm -f a.wasm

dnl vim:set shiftwidth=4 softtabstop=4 expandtab:
