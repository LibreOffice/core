#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
ETAGS=ctags -e

# Default to one make job per CPU, plus a load-average limit of the same
# number so make does not pile on new jobs while the machine is already busy.
# On a host shared by several builds each one backs off instead of all running
# a full set of jobs at once. An explicit -j or -l wins. Without nproc, no
# change. Only make 4.4 and later show -j and -l in MAKEFLAGS while parsing,
# so older makes get no default. 4.4 also added the intcmp function, which
# expands to y here and to nothing on an older make. Configure
# --with-load-limit=N to use N as the load limit instead, or
# --without-load-limit to drop it.
NPROC := $(and $(intcmp 1,1,,y),$(shell nproc 2>/dev/null))
MAKEFLAGS := $(MAKEFLAGS) \
	$(if $(findstring j,$(MAKEFLAGS)),,$(if $(NPROC),-j$(NPROC))) \
	$(if $(findstring l,$(MAKEFLAGS)),,$(if $(filter no,$(LOADLIMIT)),,$(if $(intcmp 1,1,,y),$(addprefix -l,$(or $(LOADLIMIT),$(NPROC))))))

# For `make run` skip the build-time unit test execution in test/.
export COOL_SKIP_UNITTESTS ?= $(if $(filter run run-gdb run-proxy,$(MAKECMDGOALS)),1,)

# Configure again when autogen.input changes. Only autogen.py reads that file,
# so the rules Automake generates for configure.ac are not sufficient.
# Include it here so that make restarts itself after running autogen.py.
# Note that configure will invoke `make am--depfiles` so it must be filtered here.
autogen_input_goals = $(filter-out %clean %clean-am am--depfiles,$(or $(MAKECMDGOALS),all))

# Do not use "-include", if configure fails it causes make to restart itself in an infinite loop.
include $(top_builddir)/autogen-input.mk

$(top_builddir)/autogen-input.mk: $(if $(autogen_input_goals),$(wildcard $(top_builddir)/autogen.input))
	$(if $<,@echo 'Running autogen.py again because autogen.input changed since its last run')
	$(if $<,$(PYTHON) $(abs_top_srcdir)/autogen.py)
	@echo '# Marks the autogen.input that the build tree was configured from.' > $@

DISTCLEANFILES = autogen-input.mk
CLEANFILES = clang/plugin.o clang/plugin.so

build-samples:
	$(QUIET_MKDIRP) mkdir -p $(abs_top_builddir)/test/samples
	$(QUIET_SAMPLES) $(PYTHON) $(abs_top_srcdir)/scripts/build-samples.py $(abs_top_srcdir)/test/samples $(abs_top_srcdir)/test/samples

if ENABLE_MOBILEAPP

if ENABLE_MACOSAPP
SUBDIRS = macos browser
else !ENABLE_MACOSAPP
if ENABLE_QTAPP
SUBDIRS = qt browser

else !ENABLE_QTAPP
if ENABLE_WASM
SUBDIRS = wasm browser
else !ENABLE_WASM
SUBDIRS = browser
endif !ENABLE_WASM
endif
endif

else !ENABLE_MOBILEAPP

if ENABLE_FUZZERS
# Fuzzers link against libsimd.a, which is a noinst_LIBRARIES
# built at the top level, so '.' must be in SUBDIRS. The unit
# tests in test/ scan browser/dist via TDIST, so 'browser' must
# be built too.
SUBDIRS = . browser test fuzzer
bin_PROGRAMS =

else !ENABLE_FUZZERS

SUBDIRS = browser .

if ENABLE_QTAPP
SUBDIRS += qt
endif

# The unit tests and the cypress tests need coolwsd; a --disable-server tree
# builds the browser bundle and the qt app only.
if ENABLE_SERVER
if ENABLE_TESTS
SUBDIRS += test
endif

if ENABLE_CYPRESS
SUBDIRS += cypress_test
endif
endif ENABLE_SERVER

bin_PROGRAMS =
if ENABLE_SERVER
if ENABLE_DEBUG
bin_PROGRAMS += coolwsd-inproc
endif
endif ENABLE_SERVER

endif !ENABLE_FUZZERS

export ENABLE_DEBUG

QUIET_MKDIRP = $(QUIET_MKDIRP_$(V))
QUIET_MKDIRP_ = $(QUIET_MKDIRP_$(AM_DEFAULT_VERBOSITY))
QUIET_MKDIRP_0 = @echo "  MKDIRP  " $@;

server_mans = man/coolwsd.1 \
              man/coolforkit-caps.1 \
              man/coolforkit-ns.1 \
              man/coolconvert.1 \
              man/coolconfig.1 \
              man/coolstress.1 \
              man/coolwsd-systemplate-setup.1 \
              man/coolmount.1

# Everything the server installs: binaries come via install-exec-local below,
# the rest are these primaries. All of it is skipped with --disable-server, so
# a qt app package gets only the browser bundle and the app.
if ENABLE_SERVER

dist_bin_SCRIPTS = coolwsd-systemplate-setup

man_MANS = $(server_mans)

dist_doc_DATA = wsd/README.vars \
                wsd/protocol.txt \
                wsd/file-plugin-protocol.txt \
                wsd/metrics.txt \
                wsd/healthchecks.txt \
                THIRDPARTYLICENSES

coolwsddatadir = @COOLWSD_DATADIR@

coolwsddata_DATA = discovery.xml \
                   favicon.ico

if !ENABLE_FUZZERS
# The SBOM generator hashes the installed binaries (via
# collabora-online-sbom.spdx.json: $(GBUILD_EXES)), so gate it out of fuzzer
# builds where those are not wanted.
coolwsddata_DATA += collabora-online-sbom.spdx.json
endif

coolwsdconfigdir = @COOLWSD_CONFIGDIR@

coolwsdconfig_DATA = coolwsd.xml

apache2configdir = ${sysconfdir}/apache2/conf-available

apache2config_DATA = etc/apache2/coolwsd.conf

nginxconfigdir = ${sysconfdir}/nginx/snippets

nginxconfig_DATA = etc/nginx/coolwsd.conf

endif ENABLE_SERVER

ACLOCAL_AMFLAGS = -I m4

# quick and easy for now.
include_paths = -I${top_srcdir}/common -I${top_srcdir}/net -I${top_srcdir}/wsd -I${top_srcdir}/kit ${ZLIB_CFLAGS} ${ZSTD_CFLAGS} ${PNG_CFLAGS}
if ENABLE_SSL
include_paths += ${OPENSSL_CFLAGS}
endif

AM_CPPFLAGS = -pthread \
	      ${include_paths}

if !ENABLE_DEBUG
AM_CPPFLAGS += -DNDEBUG
endif

# In the server build ${PNG_LIBS} / $(ZSTD_LIBS) are the engine's static
# liblibpng.a / libzstd.a (system shared libraries in the Flatpak and Snap
# builds).  The static libpng pulls in zlib symbols, so it must precede
# $(ZLIB_LIBS) on the link line for the linker to resolve them.
AM_LDFLAGS = ${PNG_LIBS} $(ZSTD_LIBS) $(ZLIB_LIBS)
if !ENABLE_MACOS
AM_LDFLAGS += -Wl,-E
endif

# Clang's linker doesn't like -pthread.
if !HAVE_CLANG
AM_LDFLAGS += -pthread
endif

LDADD = $(POCO_LIBS)

if ENABLE_SSL
AM_LDFLAGS += ${OPENSSL_LIBS}
endif

if ENABLE_MACOS
util_platform_cpp = common/Util-macos.cpp
else
util_platform_cpp = common/Util-linux.cpp
endif

AM_ETAGSFLAGS = --c++-kinds=+p --fields=+iaS --extra=+q -R --totals=yes --exclude=browser/node_modules --exclude=browser/dist *
AM_CTAGSFLAGS = $(AM_ETAGSFLAGS)

shared_sources = \
                 $(util_platform_cpp) \
                 common/AIHttpTransport.cpp \
                 common/Authorization.cpp \
                 common/CommandControl.cpp \
                 common/ConfigUtil.cpp \
                 common/CoolMount.cpp \
                 common/DraftStore.cpp \
                 common/FileUtil-unix.cpp \
                 common/FileUtil.cpp \
                 common/JailUtil.cpp \
                 common/Landlock.cpp \
                 common/Log-common.cpp \
                 common/Log-poco.cpp \
                 common/MobileApp.cpp \
                 common/Prefs.cpp \
                 common/ProcUtil.cpp \
                 common/Protocol.cpp \
                 common/RegexUtil.cpp \
                 common/Seccomp.cpp \
                 common/Session.cpp \
                 common/SettingsSecrets.cpp \
                 common/SigUtil-server.cpp \
                 common/Simd.cpp \
                 common/SpookyV2.cpp \
                 common/StringVector.cpp \
                 common/Syscall.cpp \
                 common/TraceEvent.cpp \
                 common/Unit-server.cpp \
                 common/Unit.cpp \
                 common/Uri.cpp \
                 common/Util-server.cpp \
                 common/Util-unix.cpp \
                 common/Util.cpp \
                 common/VersionSettings.cpp \
                 common/VersionStore.cpp \
                 common/Watchdog-unix.cpp \
                 kit/KitQueue.cpp \
                 kit/LogUI.cpp \
                 net/FakeSocket-stub.cpp \
                 net/HttpHelper.cpp \
                 net/HttpRequest.cpp \
                 net/NetUtil.cpp \
                 net/Socket-server.cpp \
                 net/Socket-unix.cpp \
                 net/Socket.cpp \
                 wsd/Exceptions.cpp
if ENABLE_SSL
shared_sources += net/Ssl.cpp
endif

coolwsd_sources = \
                  common/Crypto.cpp \
                  wsd/Admin.cpp \
                  wsd/AdminModel.cpp \
                  wsd/AIChatSession.cpp \
                  wsd/AIUtil.cpp \
                  wsd/Auth.cpp \
                  wsd/COOLWSD.cpp \
                  wsd/CacheUtil.cpp \
                  wsd/ClientRequestDispatcher.cpp \
                  wsd/CollabBroker.cpp \
                  wsd/CollabFileProxy.cpp \
                  wsd/CollabSocketHandler.cpp \
                  wsd/ClientSession.cpp \
                  wsd/ContentType.cpp \
                  wsd/DeckSpec.cpp \
                  wsd/DocumentBroker.cpp \
                  wsd/Extensions.cpp \
                  wsd/FilePlugin.cpp \
                  wsd/FilePluginSignIn.cpp \
                  wsd/FileServer.cpp \
                  wsd/FileServerUtil.cpp \
                  wsd/HealthCheck.cpp \
                  wsd/HostUtil.cpp \
                  wsd/LinkAccess.cpp \
                  wsd/LinkedFiles.cpp \
                  wsd/McpDeck.cpp \
                  wsd/McpRequests.cpp \
                  wsd/McpServer.cpp \
                  wsd/McpTools.cpp \
                  wsd/McpUploads.cpp \
                  wsd/ProofKey.cpp \
                  wsd/PreviewCache.cpp \
                  wsd/PreviewSession.cpp \
                  wsd/ProxyProtocol.cpp \
                  wsd/ProxyRequestHandler.cpp \
                  wsd/QuarantineUtil.cpp \
                  wsd/RemoteConfig.cpp \
                  wsd/RemoteDocumentBroker.cpp \
                  wsd/RemoteLinkPrefetcher.cpp \
                  wsd/RemoteLinks.cpp \
                  wsd/RequestDetails.cpp \
                  wsd/RequestVettingStation.cpp \
                  wsd/ServerAuditUtil.cpp \
                  wsd/SlideCache.cpp \
                  wsd/SpecialBrokers.cpp \
                  wsd/Storage.cpp \
                  wsd/TileCache.cpp \
                  wsd/Unzip.cpp \
                  wsd/dumpWsdState.cpp \
                  wsd/wopi/CheckFileInfo.cpp \
                  wsd/wopi/StorageConnectionManager.cpp \
                  wsd/wopi/WopiProxy.cpp \
                  wsd/wopi/WopiStorage.cpp

noinst_PROGRAMS =

if ENABLE_SERVER
noinst_LIBRARIES = libsimd.a libkitwsdglobals.a
endif

libsimd_a_SOURCES = kit/DeltaSimd.c
libsimd_a_CFLAGS = @SIMD_CFLAGS@

libkitwsdglobals_a_SOURCES = wsd/KitWSDGlobals.cpp

coolforkit_sources = \
                     kit/ChildSession.cpp \
                     kit/ForKit.cpp \
                     kit/Kit.cpp \
                     kit/KitWebSocket.cpp \
                     kit/PythonComputeEmitter.cpp

# Sources that only gbuild compiles: the tools, the two coolforkit variants and
# the kit globals.  No automake _SOURCES mentions them, so they reach the
# distribution tarball (which the packaging builds unpack and build with gbuild)
# only through EXTRA_DIST below.
gbuild_sources = \
                 kit/KitGlobals.cpp \
                 kit/forkit-main.cpp \
                 kit/forkit-variant-caps.cpp \
                 kit/forkit-variant-ns.cpp \
                 net/clientnb.cpp \
                 tools/Benchmark.cpp \
                 tools/Config.cpp \
                 tools/ConfigMigrationAssistant.cpp \
                 tools/Connect.cpp \
                 tools/KitClient.cpp \
                 tools/Stress.cpp \
                 tools/Tool.cpp \
                 tools/WebSocketDump.cpp \
                 tools/coconvert.cpp \
                 tools/map.cpp \
                 tools/mount.cpp

if ENABLE_DEBUG
coolwsd_inproc_SOURCES = $(coolwsd_sources) \
                         $(shared_sources) \
                         $(coolforkit_sources) \
                         wsd/coolwsd-inproc.cpp \
                         wsd/coolwsd-main.cpp

coolwsd_inproc_LDADD = libsimd.a libkitwsdglobals.a $(POCO_LIBS_HOST)
coolwsd_inproc_LDFLAGS = $(POCO_LIBS_WHOLE) $(AM_LDFLAGS)

if !ENABLE_SSL
coolwsd_inproc_LDADD += ${OPENSSL_LIBS}
endif

endif

wsd_headers = \
              wsd/Admin.hpp \
              wsd/AdminModel.hpp \
              wsd/AIChatSession.hpp \
              wsd/AIUtil.hpp \
              wsd/Auth.hpp \
              wsd/COOLWSD.hpp \
              wsd/COOLWSDServer.hpp \
              wsd/CacheUtil.hpp \
              wsd/ClientRequestDispatcher.hpp \
              wsd/CollabBroker.hpp \
              wsd/CollabFileProxy.hpp \
              wsd/CollabSocketHandler.hpp \
              wsd/ClientSession.hpp \
              wsd/ContentSecurityPolicy.hpp \
              wsd/ContentType.hpp \
              wsd/ConvertResponders.hpp \
              wsd/DeckSpec.hpp \
              wsd/DocumentToolDescriptions.hpp \
              wsd/DocumentBroker.hpp \
              wsd/Exceptions.hpp \
              wsd/Extensions.hpp \
              wsd/FilePlugin.hpp \
              wsd/FilePluginSignIn.hpp \
              wsd/FileServer.hpp \
              wsd/HealthCheck.hpp \
              wsd/HostUtil.hpp \
              wsd/LinkAccess.hpp \
              wsd/LinkedFiles.hpp \
              wsd/McpDeck.hpp \
              wsd/McpRequests.hpp \
              wsd/McpServer.hpp \
              wsd/McpTools.hpp \
              wsd/McpUploads.hpp \
              wsd/PlatformDesktop.hpp \
              wsd/PlatformMobile.hpp \
              wsd/PlatformUnix.hpp \
              wsd/PresetsInstall.hpp \
              wsd/Process.hpp \
              wsd/ProofKey.hpp \
              wsd/PreviewCache.hpp \
              wsd/PreviewSession.hpp \
              wsd/ProxyProtocol.hpp \
              wsd/ProxyRequestHandler.hpp \
              wsd/QuarantineUtil.hpp \
              wsd/RemoteConfig.hpp \
              wsd/RemoteDocumentBroker.hpp \
              wsd/RemoteLink.hpp \
              wsd/RemoteLinkPrefetcher.hpp \
              wsd/RemoteLinks.hpp \
              wsd/RequestDetails.hpp \
              wsd/RequestVettingStation.hpp \
              wsd/SenderQueue.hpp \
              wsd/ServerAuditUtil.hpp \
              wsd/SharedSettings.hpp \
              wsd/ServerURL.hpp \
              wsd/SlideCache.hpp \
              wsd/SpecialBrokers.hpp \
              wsd/SslConfig.hpp \
              wsd/Storage.hpp \
              wsd/TileCache.hpp \
              wsd/TileDesc.hpp \
              wsd/Unzip.hpp \
              wsd/TraceFile.hpp \
              wsd/UserMessages.hpp \
              wsd/WSDGlobals.hpp \
              wsd/wopi/CheckFileInfo.hpp \
              wsd/wopi/StorageConnectionManager.hpp \
              wsd/wopi/WopiProxy.hpp \
              wsd/wopi/WopiStorage.hpp

shared_headers = \
                 common/AIHttpTransport.hpp \
                 common/AccountPresets.hpp \
                 common/Anonymizer.hpp \
                 common/Authorization.hpp \
                 common/CharacterConverter.hpp \
                 common/Clipboard.hpp \
                 common/ClipboardData.hpp \
                 common/CODAConfig.hpp \
                 common/CommandControl.hpp \
                 common/Common.hpp \
                 common/ConfigUtil.hpp \
                 common/ContainerUtil.hpp \
                 common/CoolMount.hpp \
                 common/Crypto.hpp \
                 common/DocumentMessages.hpp \
                 common/DraftRecovery.hpp \
                 common/DraftStore.hpp \
                 common/EditorFrameForm.hpp \
                 common/EditorFrameMessages.hpp \
                 common/EditorFrameScripts.hpp \
                 common/FailurePage.hpp \
                 common/FileExtensions.hpp \
                 common/FileUtil.hpp \
                 common/Globals.hpp \
                 common/HexUtil.hpp \
                 common/HyperlinkPolicy.hpp \
                 common/IpNetwork.hpp \
                 common/JailUtil.hpp \
                 common/JsonUtil.hpp \
                 common/Landlock.hpp \
                 common/LangUtil.hpp \
                 common/Lifetime.hpp \
                 common/LoadCommand.hpp \
                 common/Log.hpp \
                 common/Message.hpp \
                 common/MobileApp.hpp \
                 common/NumUtil.hpp \
                 common/Png.hpp \
                 common/Prefs.hpp \
                 common/ProcUtil.hpp \
                 common/ThreadRole.hpp \
                 common/Protocol.hpp \
                 common/RecentFiles.hpp \
                 common/Rectangle.hpp \
                 common/RegexUtil.hpp \
                 common/RenderTiles.hpp \
                 common/RotatingToken.hpp \
                 common/SaveResult.hpp \
                 common/Thumbnail.hpp \
                 common/Seccomp.hpp \
                 common/ServerPrivateInfo.hpp \
                 common/Session.hpp \
                 common/SettingsPageMessages.hpp \
                 common/SettingsSecrets.hpp \
                 common/SettingsStorage.hpp \
                 common/SigHandlerTrap.hpp \
                 common/SigUtil.hpp \
                 common/Simd.hpp \
                 common/SpookyV2.h \
                 common/StateEnum.hpp \
                 common/StaticLogHelper.hpp \
                 common/StringVector.hpp \
                 common/Syscall.hpp \
                 common/ThreadPool.hpp \
                 common/TilePrioritizer.hpp \
                 common/TraceEvent.hpp \
                 common/Unit.hpp \
                 common/Uri.hpp \
                 common/UserTemplates.hpp \
                 common/Util.hpp \
                 common/VersionSettings.hpp \
                 common/VersionStore.hpp \
                 common/ViewSettings.hpp \
                 common/Watchdog.hpp \
                 common/base64.hpp \
                 common/security.h \
                 kit/BgSaveWatchDog.hpp \
                 kit/KitGlobals.hpp \
                 kit/KitQueue.hpp \
                 kit/LogUI.hpp \
                 net/AsyncDNS.hpp \
                 net/Buffer.hpp \
                 net/FakeSocket.hpp \
                 net/HttpHelper.hpp \
                 net/HttpRequest.hpp \
                 net/HttpServer.hpp \
                 net/NetUtil.hpp \
                 net/ServerSocket.hpp \
                 net/Socket.hpp \
                 net/Uri.hpp \
                 net/WebSocketHandler.hpp \
                 tools/Replay.hpp
if ENABLE_SSL
shared_headers += net/Ssl.hpp \
                  net/SslSocket.hpp
endif

kit_headers = \
              kit/ChildSession.hpp \
              kit/Delta.hpp \
              kit/DeltaSimd.h \
              kit/EngineLibrary.hpp \
              kit/Kit.hpp \
              kit/KitHelper.hpp \
              kit/KitWebSocket.hpp \
              kit/OomKills.hpp \
              kit/PythonComputeEmitter.hpp \
              kit/SetupKitEnvironment.hpp \
              kit/SlideCompressor.hpp \
              kit/StateRecorder.hpp \
              kit/Watermark.hpp

noinst_HEADERS = \
                 $(kit_headers) \
                 $(shared_headers) \
                 $(wsd_headers) \
                 test/HttpTestServer.hpp \
                 test/KitPidHelpers.hpp \
                 test/MockStreamSocket.hpp \
                 test/SavedEnvironmentVariable.hpp \
                 test/SecurityLabelTest.hpp \
                 test/TestWopiFileServer.hpp \
                 test/UnitHTTP.hpp \
                 test/UnitWSDClient.hpp \
                 test/WOPIUploadConflictCommon.hpp \
                 test/WopiSaveTest.hpp \
                 test/WebSocketSession.hpp \
                 test/WopiTestServer.hpp \
                 test/helpers.hpp \
                 test/lokassert.hpp \
                 test/test.hpp \
                 test/testlog.hpp \
                 tools/COOLWebSocket.hpp \
                 tools/ConfigMigrationAssistant.hpp

dist-hook:
	git log -1 --format=%h --abbrev=10 > $(distdir)/dist_git_hash 2> /dev/null || rm $(distdir)/dist_git_hash
	$(QUIET_MKDIRP) mkdir -p $(distdir)/bundled/include/COKit/
	cp @LOKIT_PATH@/COKit/COKit.hxx \
	   @LOKIT_PATH@/COKit/COKitTypes.hxx \
	   @LOKIT_PATH@/COKit/COKitInit.h \
	   $(distdir)/bundled/include/COKit/
# Generate the localization maps, browser/src/unocommands.js,
# browser/l10n/uno/*.json and browser/src/unoshortcuts.json into the tarball from
# the engine sources. These are not committed to git and the engine is not part
# of the tarball, so the from-tarball build relies on these shipped copies (the
# engine is present here, in the git checkout where make dist runs). genlangmaps
# runs first because unocommands.py --translate is driven by the generated
# uno-localizations.json.
	$(PYTHON) $(abs_top_srcdir)/scripts/genlangmaps.py $(distdir) $(abs_top_srcdir)/engine
	$(PYTHON) $(abs_top_srcdir)/scripts/unocommands.py --update $(distdir) $(abs_top_srcdir)/engine
	$(PYTHON) $(abs_top_srcdir)/scripts/unocommands.py --translate $(distdir) $(abs_top_srcdir)/engine/translations
	$(PYTHON) $(abs_top_srcdir)/scripts/unoshortcuts.py --update $(distdir) $(abs_top_srcdir)/engine

EXTRA_DIST = \
             $(server_mans) \
             $(gbuild_sources) \
             README.md \
             SBOM.md \
             THIRDPARTYLICENSES \
             coolwsd.service \
             coolwsd.spec \
             coolwsd.xml.in \
             debian/apparmor-profile \
             debian/changelog \
             debian/compat \
             debian/control \
             debian/coolwsd-deprecated.install \
             debian/coolwsd-deprecated.postinst \
             debian/coolwsd.install \
             debian/coolwsd.postinst \
             debian/coolwsd.postrm \
             debian/coolwsd.preinst \
             debian/coolwsd.service \
             debian/copyright \
             debian/rules \
             debian/source/format \
             discovery.xml \
             etc/apache2/coolwsd.conf \
             etc/ca-chain.cert.pem \
             etc/cert.pem \
             etc/key.pem \
             etc/nginx/coolwsd.conf \
             favicon.ico \
             gbuild/Executable_clientnb.mk \
             gbuild/Executable_coconvert.mk \
             gbuild/Executable_connect.mk \
             gbuild/Executable_coolbench.mk \
             gbuild/Executable_coolconfig.mk \
             gbuild/Executable_coolconvert.mk \
             gbuild/Executable_coolforkit-caps.mk \
             gbuild/Executable_coolforkit-ns.mk \
             gbuild/Executable_coolmap.mk \
             gbuild/Executable_coolmount.mk \
             gbuild/Executable_coolsocketdump.mk \
             gbuild/Executable_coolstress.mk \
             gbuild/Executable_coolwsd.mk \
             gbuild/Executable_lokitclient.mk \
             gbuild/Makefile \
             gbuild/Module_gbuild.mk \
             gbuild/StaticLibrary_dummytraceevent.mk \
             gbuild/StaticLibrary_forkit.mk \
             gbuild/StaticLibrary_forkitmain.mk \
             gbuild/StaticLibrary_globals.mk \
             gbuild/StaticLibrary_kitglobals.mk \
             gbuild/StaticLibrary_shared.mk \
             gbuild/StaticLibrary_simd.mk \
             gbuild/StaticLibrary_wsd.mk \
             gbuild/StaticLibrary_wsdglobals.mk \
             gbuild/pch/precompiled_shared.cxx \
             gbuild/pch/precompiled_shared.hxx \
             gbuild/pch/precompiled_wsd.cxx \
             gbuild/pch/precompiled_wsd.hxx \
             scripts/coolwsd-file-plugin-passthrough \
             scripts/create-product-sbom.py \
             scripts/create-sbom.py \
             scripts/sbom-externals.json \
             scripts/genlangmaps.py \
             scripts/refresh-git-hooks \
             scripts/unocommands.py \
             scripts/unoshortcuts.py

if ENABLE_FUZZERS
CLEANUP_COMMAND=true
else
# Use coolwsd to cleanup jails, if any. If it fails, we may have a broken/old coolwsd binary, remove it to rebuild.
# A CI box may switch branches without cleaning up the binaries, if coolwsd from a broken branch is used here
# it will fail all subsequent builds, until it's rebuilt from the new branch. So removing coolwsd after failing is needed.
CLEANUP_COMMAND=if test -s ./coolwsd -a -x ./coolwsd; then echo "Cleaning up..." && ./coolwsd --disable-cool-user-checking --cleanup --o:logging.level=trace || rm -f ./coolwsd; fi
endif

CLEANUP_COVERAGE=rm -rf ${abs_top_srcdir}/gcov; find . -iname "*.gcda" -delete

if ENABLE_SERVER
GBUILD_EXES = coolconfig coolconvert coolforkit-caps coolforkit-ns coolmount coolstress coolwsd

GBUILD_EXES_NOINST = clientnb coconvert connect coolbench coolmap coolsocketdump lokitclient
else
GBUILD_EXES =

GBUILD_EXES_NOINST =
endif

build-gbuild: FORCE
	$(MAKE) $(if $(verbose),,-s) -C $(abs_top_srcdir)/gbuild BUILDDIR=$(ENGINE_BUILDDIR) ONLINE.SRCDIR=$(abs_top_srcdir) ONLINE.BUILDDIR=$(abs_top_builddir) ONLINE.CAP_LIBS='$(CAP_LIBS)' ONLINE.SIMD_CFLAGS='$(SIMD_CFLAGS)' ONLINE.WARNING_CXXFLAGS='$(WARNING_CXXFLAGS)' Module_gbuild
$(GBUILD_EXES) $(GBUILD_EXES_NOINST): build-gbuild

# The qt app links libwsd.a and libshared.a from gbuild. With --disable-server
# nothing else of the gbuild module is wanted, so build just those two.
build-qtapp-gbuild-libs: FORCE
	$(MAKE) $(if $(verbose),,-s) -C $(abs_top_srcdir)/gbuild BUILDDIR=$(ENGINE_BUILDDIR) ONLINE.SRCDIR=$(abs_top_srcdir) ONLINE.BUILDDIR=$(abs_top_builddir) ONLINE.CAP_LIBS='$(CAP_LIBS)' ONLINE.SIMD_CFLAGS='$(SIMD_CFLAGS)' ONLINE.WARNING_CXXFLAGS='$(WARNING_CXXFLAGS)' StaticLibrary_shared StaticLibrary_wsd

# Similar to build-gbuild, but for the --enable-fuzzers case.
build-fuzzer-gbuild-libs: FORCE
	$(MAKE) $(if $(verbose),,-s) -C $(abs_top_srcdir)/gbuild BUILDDIR=$(ENGINE_BUILDDIR) ONLINE.SRCDIR=$(abs_top_srcdir) ONLINE.BUILDDIR=$(abs_top_builddir) ONLINE.CAP_LIBS='$(CAP_LIBS)' ONLINE.SIMD_CFLAGS='$(SIMD_CFLAGS)' ONLINE.WARNING_CXXFLAGS='$(WARNING_CXXFLAGS)' ONLINE.FUZZER_CFLAGS='-fsanitize=fuzzer-no-link' StaticLibrary_shared StaticLibrary_wsd StaticLibrary_forkit StaticLibrary_dummytraceevent

FORCE:

if HAVE_LO_PATH

SYSTEM_STAMP = @SYSTEMPLATE_PATH@/system_stamp
RUN_GDB = $(if $(GDB_FRONTEND),$(GDB_FRONTEND),gdb --tui --args)
TEST_APPARMOR=$(shell if test 1 -eq `cat /proc/sys/kernel/apparmor_restrict_unprivileged_userns 2> /dev/null || echo 0`; then echo "enabled"; fi)
ENABLE_NAMESPACE = $(if $(TEST_APPARMOR),podman unshare,)

LANDLOCK_ENV = COOL_FORCE_LANDLOCK=1

if ENABLE_FUZZERS
CLEANUP_DEPS=
else
CLEANUP_DEPS=coolwsd coolmount coolforkit-caps coolforkit-ns
endif

# Build coolwsd and coolmount first, so we can cleanup before updating
# the systemplate directory, which we can't rm if it's mounted.
$(SYSTEM_STAMP): ${top_srcdir}/coolwsd-systemplate-setup $(CLEANUP_DEPS)
	$(CLEANUP_COMMAND)
	if test "z@SYSTEMPLATE_PATH@" != "z"; then \
		chmod u+w -R --silent "@SYSTEMPLATE_PATH@"; \
		(rm -rf "@SYSTEMPLATE_PATH@" || \
			echo "WARNING: failed to remove the systemplate") && \
		${top_srcdir}/coolwsd-systemplate-setup "@SYSTEMPLATE_PATH@" "@LO_PATH@" && \
		touch $@; \
	fi

@JAILS_PATH@:
	@$(CLEANUP_COMMAND)
	$(QUIET_MKDIRP) mkdir -p $@

@CACHE_PATH@:
	@$(CLEANUP_COMMAND)
	$(QUIET_MKDIRP) mkdir -p $@

presets-dir:
	@rm -rf $(abs_top_builddir)/test/data/presets
	@mkdir -p $(abs_top_builddir)/test/data
	@cp -r $(abs_top_srcdir)/test/data/presets-default $(abs_top_builddir)/test/data/presets

cleanup:
	$(CLEANUP_COMMAND)

# Always cleanup before removing the binaries.
# Note: this can break with -j option!
clean-am: cleanup clean-binPROGRAMS clean-generic clean-libtool clean-local clean-noinstLIBRARIES clean-noinstPROGRAMS mostlyclean-am

clean-local:
	$(CLEANUP_COMMAND)
	if test "z@SYSTEMPLATE_PATH@" != "z"; then rm -rf "@SYSTEMPLATE_PATH@" || echo "WARNING: failed to remove the systemplate"; fi
	if test "z@JAILS_PATH@" != "z"; then rm -rf "@JAILS_PATH@" || echo "WARNING: failed to remove all jails cleanly"; fi
	if test "z@CACHE_PATH@" != "z"; then rm -rf "@CACHE_PATH@" || echo "WARNING: failed to remove all cache cleanly"; fi
	rm -rf loolconfig loolconvert loolforkit loolmap loolmount # kill old binaries
	if test -f config.h && test -f "$(ENGINE_BUILDDIR)/config_host.mk"; then $(MAKE) $(if $(verbose),,-s) -C $(abs_top_srcdir)/gbuild BUILDDIR=$(ENGINE_BUILDDIR) ONLINE.SRCDIR=$(abs_top_srcdir) ONLINE.BUILDDIR=$(abs_top_builddir) Module_gbuild.clean; else rm -f $(GBUILD_EXES) $(GBUILD_EXES_NOINST); fi
	rm -f .dir
	rm -rf loolwsd loolwsd_fuzzer coolwsd_fuzzer loolstress loolsocketdump
	rm -rf collabora-online-sbom.spdx.json
	rm -rf sbom-scan
	rm -rf test/data/presets
	rm -f $(abs_top_srcdir)/test/samples/*-edit.*
	$(CLEANUP_COVERAGE)

if ENABLE_DEBUG
# can write to /tmp/coolwsd.log
  OUTPUT_TO_FILE=true
  FIND_FREE_PORT_PARAM=--find-free-port
else
# can't write to /var/log/coolwsd.log
  OUTPUT_TO_FILE=false
endif

QUIET_SAMPLES = $(QUIET_SAMPLES_$(V))
QUIET_SAMPLES_ = $(QUIET_SAMPLES_$(AM_DEFAULT_VERBOSITY))
QUIET_SAMPLES_0 = @echo "  SAMPLES " $@;

QUIET_SBOM = $(QUIET_SBOM_$(V))
QUIET_SBOM_ = $(QUIET_SBOM_$(AM_DEFAULT_VERBOSITY))
QUIET_SBOM_0 = @echo "  SBOM    " $@;

setup-wsd: all @JAILS_PATH@ @CACHE_PATH@ presets-dir build-samples
	@echo "Launching coolwsd"
	@fc-cache "@LO_PATH@"/share/fonts/truetype
	@echo

COMMON_PARAMS = \
	$(FIND_FREE_PORT_PARAM) \
	$(if $(TEST_APPARMOR),--disable-cool-user-checking) \
	--o:sys_template_path="@SYSTEMPLATE_PATH@" \
	--o:child_root_path="@JAILS_PATH@" \
	--o:cache_files.path="@CACHE_PATH@" \
	--o:storage.filesystem[@allow]=true \
	--o:ssl.cert_file_path="$(abs_top_srcdir)/etc/cert.pem" \
	--o:ssl.key_file_path="$(abs_top_srcdir)/etc/key.pem" \
	--o:ssl.ca_file_path="$(abs_top_srcdir)/etc/ca-chain.cert.pem" \
	--o:admin_console.username=admin --o:admin_console.password=admin

check-apparmour-namespaces:
	@if test "${TEST_APPARMOR}" = "enabled"; then \
		echo apparmor_restrict_unprivileged_userns is enabled, which blocks user namespaces; \
	        (which podman > /dev/null 2>&1 && echo "Using podman unshare to workaround") || \
		(echo "WARNING: to workaround this, either (a) disable with sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0 or (b) install podman" && false); \
	fi

# Targets for make check that only server builds with an engine path define:
SERVER_CHECK_DEPS = presets-dir check-apparmour-namespaces

run: setup-wsd
	$(LANDLOCK_ENV) ./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=${OUTPUT_TO_FILE} --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=${OUTPUT_TO_FILE} \
			--o:trace_event[@enable]=true \
			$(RUN_EXTRA)

namespace-run: setup-wsd check-apparmour-namespaces $(SYSTEM_STAMP)
	$(ENABLE_NAMESPACE) ./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=${OUTPUT_TO_FILE} --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=${OUTPUT_TO_FILE} \
			--o:trace_event[@enable]=true \
			$(RUN_EXTRA)

run-nocaps: setup-wsd
	./coolwsd $(COMMON_PARAMS) \
			--o:security.capabilities=false \
			--o:logging.file[@enable]=${OUTPUT_TO_FILE} --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=${OUTPUT_TO_FILE} \
			--o:trace_event[@enable]=true \
			$(RUN_EXTRA)

# scripts/cool-proxy.py runs coolwsd, puts itself in front of it on the first free port from
# 9980 up, and drops each WebSocket 10 seconds after its first status:, so the browser has to
# reconnect.
# The proxy reads the port that coolwsd picked from its console output, and rewrites the URLs
# coolwsd prints to point at the proxy.
if ENABLE_SSL
PROXY_WSD_PARAMS =
else
PROXY_WSD_PARAMS = --disable-ssl
endif

run-proxy: setup-wsd
	$(LANDLOCK_ENV) $(PYTHON) $(abs_top_srcdir)/scripts/cool-proxy.py -- \
		./coolwsd $(COMMON_PARAMS) $(PROXY_WSD_PARAMS) \
			--o:logging.file[@enable]=${OUTPUT_TO_FILE} --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=${OUTPUT_TO_FILE} \
			--o:trace_event[@enable]=true \
			$(RUN_EXTRA)

if ENABLE_DEBUG
run-one: setup-wsd
	$(LANDLOCK_ENV) ./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=true --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=true \
			--singlekit

run-inproc: setup-wsd
	@echo "Launching coolwsd-inproc"
	./coolwsd-inproc $(COMMON_PARAMS) \
			--o:logging.file[@enable]=true --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=true

run-massif-inproc: setup-wsd
	@echo "Launching coolwsd under valgrind for single process"
	$(ENABLE_NAMESPACE) valgrind --tool=massif --num-callers=64 --trace-children=no -v \
		./coolwsd-inproc $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=false

run-heaptrack-inproc: setup-wsd
	@echo "Launching coolwsd under heaptrack for single process"
	$(ENABLE_NAMESPACE) heaptrack \
		./coolwsd-inproc $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=false
endif

sync-writer:
	browser-sync start --config browsersync-config.js --startPath "browser/96c23f663/debug.html?file_path=/$(abs_top_srcdir)/test/samples/writer-edit.fodt"

sync-calc:
	browser-sync start --config browsersync-config.js --startPath "browser/96c23f663/debug.html?file_path=/$(abs_top_srcdir)/test/samples/calc-edit.ods"

sync-impress:
	browser-sync start --config browsersync-config.js --startPath "browser/96c23f663/debug.html?file_path=/$(abs_top_srcdir)/test/samples/impress-edit.fodp"

run-trace: setup-wsd
	$(LANDLOCK_ENV) ./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=false \
			--o:trace[@enable]=true --o:trace.path=${builddir}/trace.txt.gz \
			--o:trace.outgoing.record=false

run-valgrind: setup-wsd
	@echo "Launching coolwsd under valgrind (but not forkit/coolkit, yet)"
	$(LANDLOCK_ENV) valgrind --tool=memcheck --trace-children=no -v --read-var-info=yes \
		./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=false

run-gdb: setup-wsd
	@echo "Launching coolwsd under gdb"
	$(LANDLOCK_ENV) $(RUN_GDB) \
		./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=error \
			--o:logging_ui_cmd.file[@enable]=false

run-callgrind: setup-wsd
	@echo "Launching coolwsd under valgrind's callgrind"
	$(LANDLOCK_ENV) valgrind --tool=callgrind --simulate-cache=yes --dump-instr=yes --num-callers=50 --error-limit=no --trace-children=yes \
		./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=error \
			--o:logging_ui_cmd.file[@enable]=false

run-strace: setup-wsd
	@echo "Launching coolwsd under strace"
	$(LANDLOCK_ENV) strace -o strace.log -f -tt -s 256 \
		./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=false --o:logging.level=error \
			--o:logging_ui_cmd.file[@enable]=false

run-tcmalloc: setup-wsd
	@echo "Launching coolwsd under tcmalloc"
	if ! ldconfig -p|grep -q libtcmalloc.so.4; then \
		echo Install your distro provided tcmalloc packages. Fedora: gperftools-libs, Debian: libgoogle-perftools4; \
		exit 1; \
	fi
	@echo see https://gperftools.github.io/gperftools/heapprofile.html for Modifying Runtime Behavior via env variables
	$(LANDLOCK_ENV) LD_PRELOAD=libtcmalloc.so.4 ./coolwsd $(COMMON_PARAMS) \
			--o:logging.file[@enable]=${OUTPUT_TO_FILE} --o:logging.level=trace \
			--o:logging_ui_cmd.file[@enable]=${OUTPUT_TO_FILE} \
			--o:trace_event[@enable]=true

else

SYSTEM_STAMP =

endif

systemplate: $(SYSTEM_STAMP)

if ENABLE_FUZZERS
ALL_LOCAL_DEPS=build-fuzzer-gbuild-libs
else
if ENABLE_SERVER
ALL_LOCAL_DEPS=coolwsd
else
ALL_LOCAL_DEPS=build-qtapp-gbuild-libs
endif
endif

if ENABLE_SERVER
all-local: $(ALL_LOCAL_DEPS) @JAILS_PATH@ @CACHE_PATH@
	@abs_srcdir='$(abs_top_srcdir)' $(abs_top_srcdir)/scripts/refresh-git-hooks
else
all-local: $(ALL_LOCAL_DEPS)
	@abs_srcdir='$(abs_top_srcdir)' $(abs_top_srcdir)/scripts/refresh-git-hooks
endif

# just run the build without any tests
build-nocheck: all-am

endif

if ENABLE_QTAPP_TESTS
check-qtapp:
	$(MAKE) $(AM_MAKEFLAGS) -C qt check-qtapp
endif ENABLE_QTAPP_TESTS

distclean-local:
	rm -rf $(top_srcdir)/scripts/__pycache__

# Override automake's distclean and maintainer-clean to defer cleanup of files and directories that
# must not disappear during the recursive descent through SUBDIRS (which lists "." in the middle):

EMPTY_DEPDIRS = \
	common/.deps \
	fuzzer/.deps \
	kit/.deps \
	net/.deps \
	tools/.deps \
	wasm/.deps \
	wsd/.deps \
	wsd/wopi/.deps

distclean: distclean-recursive
	-rm -f $(am__CONFIG_DISTCLEAN_FILES)
	-rm -f Makefile
	rm -rf $(EMPTY_DEPDIRS)

maintainer-clean: maintainer-clean-recursive
	-rm -f $(am__CONFIG_DISTCLEAN_FILES)
	-rm -rf $(top_srcdir)/autom4te.cache
	-rm -f Makefile
	rm -rf $(EMPTY_DEPDIRS)
	rm -f $(top_srcdir)/Makefile.in $(top_srcdir)/aclocal.m4 $(top_srcdir)/compile $(top_srcdir)/config.guess $(top_srcdir)/config.sub $(top_srcdir)/config_unused.h.in $(top_srcdir)/config_unused.h.in~ $(top_srcdir)/configure $(top_srcdir)/configure~ $(top_srcdir)/depcomp $(top_srcdir)/install-sh $(top_srcdir)/ltmain.sh $(top_srcdir)/missing
	rm -rf $(top_srcdir)/m4

define file_target
$(1): $(2)

endef

define file_targets
$(foreach file,$(1),$(call file_target,$(file),$(patsubst %.cmd,%.cpp,$(file))))
endef

CLANGXX_COMPILE_FLAGS=clang++ $(DEFS) $(DEFAULT_INCLUDES) $(INCLUDES) \
	$(AM_CPPFLAGS) $(CPPFLAGS) $(AM_CXXFLAGS) $(CXXFLAGS)

JSON_COMPILE_FLAGS=$(subst ",\",$(subst \,\\,$(CLANGXX_COMPILE_FLAGS)))

all_compiled_sources = $(sort \
	$(shared_sources) \
	$(coolwsd_sources) \
	$(coolforkit_sources) \
	wsd/coolwsd-main.cpp \
	$(libsimd_a_SOURCES) \
	$(libkitwsdglobals_a_SOURCES) \
)

JSON_COMPILE_SRC = $(patsubst %.cpp,%.cmd,$(filter %.cpp,$(all_compiled_sources)))

$(eval $(call file_targets,$(JSON_COMPILE_SRC)))

.cpp.cmd:
	@echo -n "{\"directory\":\"$(abs_builddir)\",\"command\":\"" > $@
	@echo -n $(JSON_COMPILE_FLAGS) >> $@
	@echo -n " -o $(patsubst %.cpp,%.o,$<) -c $<\",\"file\":\"$<\"}" >> $@

$(abs_srcdir)/compile_commands.json: $(JSON_COMPILE_SRC)
	@$(MAKE) -C test compile_commands
	@echo -n "[" > $@
	@sep=""; \
	for file in $(JSON_COMPILE_SRC) $$(find test -name '*.cmd' 2>/dev/null) ; \
	do \
		printf '%s\n' "$$sep"; \
		cat $$file; \
		rm -f $$file; \
		sep=","; \
	done >> $@
	@echo "" >> $@
	@echo -n "]" >> $@

compile_commands: $(abs_srcdir)/compile_commands.json

$(abs_srcdir)/.clangd: config.d/clangd.am
	@sed -e 's|@COOL_DIR@|${abs_srcdir}|g' -e 's|@LOKIT_DIR@|${LOKIT_PATH}|g' $< > $@

dot_clangd: $(abs_srcdir)/.clangd

$(abs_srcdir)/Doxyfile.cpp.cfg: config.d/Doxyfile.cpp.in
	@sed -e 's|@COOL_DIR@|${abs_srcdir}|g' -e 's|@LOKIT_DIR@|${LOKIT_PATH}|g' -e 's|@COOL_VERSION@|${COOLWSD_VERSION}|g' $< > $@

doxygen: $(abs_srcdir)/Doxyfile.cpp.cfg
	rm -rf doc/cpp
	$(QUIET_MKDIRP) mkdir -p doc/cpp
	doxygen $(abs_srcdir)/Doxyfile.cpp.cfg

$(abs_srcdir)/.vscode/settings.json: config.d/vscode/settings.json.am
	$(QUIET_MKDIRP) mkdir -p $(abs_srcdir)/.vscode
	sed -e 's|@COOL_DIR@|${abs_srcdir}|g' -e 's|@LOKIT_DIR@|${LOKIT_PATH}|g' $< > $@

$(abs_srcdir)/.vscode/online.code-workspace: config.d/vscode/online.code-workspace.am
	$(QUIET_MKDIRP) mkdir -p $(abs_srcdir)/.vscode
	sed -e 's|@COOL_DIR@|${abs_srcdir}|g' -e 's|@LOKIT_DIR@|${LOKIT_PATH}|g' $< > $@

gen-clangd: $(abs_srcdir)/compile_commands.json $(abs_srcdir)/.clangd

gen-vscode: gen-clangd $(abs_srcdir)/.vscode/settings.json $(abs_srcdir)/.vscode/online.code-workspace

clean-clangd:
	cd $(abs_srcdir) && rm -f .clangd

clean-vscode: clean-clangd
	cd $(abs_srcdir) && rm -rf .vscode

browser/node_modules: browser/package.json browser/npm-shrinkwrap.json browser/node_shrinkpack
	@cd browser && cp npm-shrinkwrap.json package-lock.json && UV_USE_IO_URING=0 npm ci --offline

eslint: browser/node_modules
	@$(MAKE) -C browser eslint

prettier: browser/node_modules
	@$(MAKE) -C browser prettier

prettier-write: browser/node_modules
	@$(MAKE) -C browser prettier-write

stylelint: browser/node_modules
	@$(MAKE) -C browser stylelint

stylelint-write: browser/node_modules
	@$(MAKE) -C browser stylelint-write

if ENABLE_SERVER
install-exec-hook:
	cd $(DESTDIR)$(bindir) && \
	test -e coolconfig && $(LN_S) coolconfig loolconfig || true; \
	test -e coolwsd && $(LN_S) coolwsd loolwsd || true; \
	test -e coolwsd-systemplate-setup && $(LN_S) coolwsd-systemplate-setup loolwsd-systemplate-setup || true

install-exec-local: $(GBUILD_EXES)
	test -z "$(GBUILD_EXES)" || $(MKDIR_P) "$(DESTDIR)$(bindir)"
	for exe in $(GBUILD_EXES); do $(INSTALL_PROGRAM) "$$exe" "$(DESTDIR)$(bindir)/$$exe"; done
endif ENABLE_SERVER

stress_file=$(abs_top_srcdir)/test/data/hello-world.odt
trace_dir=$(abs_top_srcdir)/test/traces
stress:
	@cp $(abs_top_srcdir)/test/data/hello.odt $(stress_file)
	@echo "Watch at: https://localhost:9980/browser/12345/cool.html?file_path=$(stress_file)"
	./coolstress wss://localhost:9980 \
		$(stress_file) $(trace_dir)/writer-quick.txt \
		$(stress_file) $(trace_dir)/writer-add-bullet.txt \
		$(stress_file) $(trace_dir)/writer-mash-text-table.txt \
		$(stress_file) $(trace_dir)/writer-document-edit.txt \
		$(stress_file) $(trace_dir)/writer-mash-text-table.txt \
		$(stress_file) $(trace_dir)/writer-hello-shape.txt \
		$(stress_file) $(trace_dir)/writer-quick.txt

if ENABLE_CODE_COVERAGE
GIT_BRANCH := $(shell git symbolic-ref --short HEAD)
GIT_HASH := $(shell git log -1 --format=%h --abbrev=10)
GEN_COVERAGE_COMMAND=$(QUIET_MKDIRP) mkdir -p ${abs_top_srcdir}/gcov && \
lcov --no-external --capture --rc 'lcov_excl_line=' --rc 'lcov_excl_br_line=LOG_|TST_|LOK_|WSD_|TRANSITION|assert' \
--compat libtool=on --directory ${abs_top_srcdir}/. --output-file ${abs_top_srcdir}/gcov/cool.coverage.test.info && \
genhtml --prefix ${abs_top_srcdir}/. --ignore-errors source ${abs_top_srcdir}/gcov/cool.coverage.test.info \
--legend --title "${GIT_BRANCH} @ ${GIT_HASH}" --output-directory=${abs_top_srcdir}/gcov/html && \
echo "Code-Coverage report generated in ${abs_top_srcdir}/gcov/html"
else
GEN_COVERAGE_COMMAND=true
endif

# typically the system nss won't work in a jail and fail to init which is fatal for
# exporting to pdf, which is something that gets tested
check-for-system-nss:
	@if test -e "@LO_PATH@/../config_host.mk"; then \
		if grep -q SYSTEM_NSS=TRUE "@LO_PATH@/../config_host.mk"; then \
			echo make check will fail unless core is configured using --without-system-nss; \
			exit 1; \
		fi \
	fi

# The snap manifest still spells out its --with-lang= line, so the
# snap/snapcraft.yaml list must match Langs.conf. (The flatpak manifest reads
# Langs.conf directly at build time, so it needs no such check.)
check-snap-langs:
	@distro_lang=`grep -h '^--with-lang=' $(top_srcdir)/engine/distro-configs/Langs.conf | sed 's/^--with-lang=//'`; \
	snap_lang=`grep -h '"--with-lang=' $(top_srcdir)/snap/snapcraft.yaml | sed 's/.*"--with-lang=//; s/".*//'`; \
	if test -z "$$distro_lang" || test -z "$$snap_lang"; then \
		echo "ERROR: failed to extract --with-lang= from Langs.conf or the snap manifest" >&2; \
		exit 1; \
	fi; \
	if test "$$distro_lang" != "$$snap_lang"; then \
		echo "ERROR: --with-lang= lists in Langs.conf and the snap manifest differ:" >&2; \
		echo "  engine/distro-configs/Langs.conf: $$distro_lang" >&2; \
		echo "  snap/snapcraft.yaml:              $$snap_lang" >&2; \
		echo "Update one to match the other." >&2; \
		exit 1; \
	fi

check-recursive: eslint $(SERVER_CHECK_DEPS)

check: all-local check-for-system-nss check-snap-langs prettier eslint $(SERVER_CHECK_DEPS) check-recursive
	$(GEN_COVERAGE_COMMAND)

coverage-report:
	$(GEN_COVERAGE_COMMAND)

coverage-clean:
	$(CLEANUP_COVERAGE)

# a) -D/usr/include, don't care about system headers
# b) -xProtocolHandlerInterface, this class poses a problem for pahole 1.29
# (https://github.com/acmel/dwarves/issues/38 might be relevant)
# c) Redirect stderr to /dev/null because there are a lot of dwarf parse
# warnings: 'template_parameter_pack__load_params: DW_TAG_template_value_parameter'
# possibly related to https://gcc.gnu.org/wiki/TemplateParmsDwarf
check-struct-packing:
	@echo Note: results only reliable with clang++ and CXXFLAGS=-fno-eliminate-unused-debug-types
	@if pahole -D/usr/include -x ProtocolHandlerInterface -P coolwsd 2> /dev/null | grep .; then \
		echo you can examine each candidate with pahole -S -R --class_name=CANDIDATE coolwsd; \
		exit 1; \
	fi
	@echo coolwsd struct packing is acceptably optimal

czech: all-local presets-dir
	@test -f browser/dist/cool.html || $(MAKE) -C browser
	@echo "Running unit-tests only"
	$(MAKE) check -C test

collabora-online-sbom.spdx.json: $(GBUILD_EXES) coolwsd.xml \
		$(abs_top_srcdir)/scripts/create-sbom.py \
		$(abs_top_srcdir)/scripts/sbom-externals.json \
		$(abs_top_builddir)/browser/npm-shrinkwrap.json
	@$(MAKE) $(AM_MAKEFLAGS) -C browser sbom-shipped-js.txt
	$(QUIET_SBOM) $(PYTHON) $(abs_top_srcdir)/scripts/create-sbom.py \
		--srcdir $(abs_top_srcdir) \
		--builddir $(abs_top_builddir) \
		--engine-builddir $(ENGINE_BUILDDIR) \
		--branding-theme "$(BRANDING_THEME)" \
		--version $(PACKAGE_VERSION)

# Consistency checks for the SBOM inputs: annotations in
# scripts/sbom-externals.json vs gbuild, POCO's bundled sources, the npm
# shrinkwrap, and the direct-dependency policy for THIRDPARTYLICENSES.
sbom-check:
	@$(MAKE) $(AM_MAKEFLAGS) -C browser sbom-shipped-js.txt
	$(PYTHON) $(abs_top_srcdir)/scripts/create-sbom.py \
		--srcdir $(abs_top_srcdir) \
		--builddir $(abs_top_builddir) \
		--engine-builddir $(ENGINE_BUILDDIR) \
		--branding-theme "$(BRANDING_THEME)" \
		--check

# Check the SBOM's cpe23 identifiers against a vulnerability database: an
# identifier that matches nothing hides every CVE of that component, which is
# not visible in a scan - the scan just comes back clean. Needs grype's
# database ('grype db update'), so this is a maintainer target, not part of
# the build or 'make check'.
sbom-audit: collabora-online-sbom.spdx.json
	$(PYTHON) $(abs_top_srcdir)/scripts/audit-sbom-cpes.py \
		$(ENGINE_BUILDDIR)/workdir/CustomTarget/instsetoo_native/sbom/*-sbom.spdx.json \
		$(abs_top_builddir)/collabora-online-sbom.spdx.json

# Report bundled components that are behind their latest upstream release.
# A vulnerability scan cannot answer this: a component several releases old
# with no CVEs yet scans clean. Queries release-monitoring.org, so it needs
# network access.
sbom-freshness: collabora-online-sbom.spdx.json
	$(PYTHON) $(abs_top_srcdir)/scripts/check-external-freshness.py \
		$(ENGINE_BUILDDIR)/workdir/CustomTarget/instsetoo_native/sbom/*-sbom.spdx.json \
		$(abs_top_builddir)/collabora-online-sbom.spdx.json

# Scan the SBOMs with grype (and trivy, if installed) and read the findings
# against the VEX: reports what is new or still in triage, and the fixed
# versions where known. Needs grype's database like sbom-audit; set
# SBOM_SCAN_REQUIRE_TRIVY=1 to fail instead of scanning without trivy.
sbom-scan: collabora-online-sbom.spdx.json
	$(PYTHON) $(abs_top_srcdir)/scripts/scan-sbom.py \
		--vex $(abs_top_srcdir)/docker/from-packages/vex/cool.vex.json \
		--out-dir $(abs_top_builddir)/sbom-scan \
		--product-version $(PACKAGE_VERSION) \
		$(if $(filter 1,$(SBOM_SCAN_REQUIRE_TRIVY)),--require-trivy) \
		$(ENGINE_BUILDDIR)/workdir/CustomTarget/instsetoo_native/sbom/*-sbom.spdx.json \
		$(abs_top_builddir)/collabora-online-sbom.spdx.json

# The SBOM of a Collabora Office desktop product, run by its packaging on the
# product as it ships (see scripts/create-product-sbom.py and SBOM.md). The
# Windows app's configure names the engine build tree LOBUILDDIR only.
#   make product-sbom PRODUCT_SBOM_STEP=all|stage|finalize \
#        PRODUCT_SBOM_ARGS="--platform ... --tree ... --engine-root ..."
PRODUCT_SBOM_STEP ?= all
product-sbom:
	@$(MAKE) $(AM_MAKEFLAGS) -C browser sbom-shipped-js.txt
	$(PYTHON) $(abs_top_srcdir)/scripts/create-product-sbom.py \
		$(PRODUCT_SBOM_STEP) \
		$(if $(filter finalize,$(PRODUCT_SBOM_STEP)),, \
			--srcdir $(abs_top_srcdir) \
			--builddir $(abs_top_builddir) \
			--engine-builddir $(or $(ENGINE_BUILDDIR),$(LOBUILDDIR))) \
		$(PRODUCT_SBOM_ARGS)

.PHONY: cleanup setup-wsd systemplate sbom-check sbom-audit sbom-freshness sbom-scan product-sbom
