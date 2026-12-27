#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
# Cap threadpools to 4 threads.
export MAX_CONCURRENCY=4

DIST_FOLDER ?= $(abs_top_builddir)/browser/dist

# unittest: tests that run a captive coolwsd as part of themselves.
if ENABLE_FUZZERS
check_PROGRAMS =
noinst_PROGRAMS =
else
check_PROGRAMS = fakesockettest
noinst_PROGRAMS = fakesockettest unittest unithttplib clienttest
endif

include_paths = ${ZLIB_CFLAGS} ${ZSTD_CFLAGS} ${PNG_CFLAGS}
if ENABLE_SSL
include_paths += ${OPENSSL_CFLAGS}
endif

if ENABLE_MACOS
util_platform_cpp = ../common/Util-macos.cpp
else
util_platform_cpp = ../common/Util-linux.cpp
endif

# The test code compiles with the C++ flags configure chose for it, TEST_CXXFLAGS in configure.ac,
# which build it without optimization. They replace CXXFLAGS for this directory because the
# compile rule puts CXXFLAGS last, so an optimization level in it would otherwise win.
CXXFLAGS = @TEST_CXXFLAGS@

AM_CXXFLAGS = $(CPPUNIT_CFLAGS) -DTDOC=\"$(abs_top_srcdir)/test/data\" -DTDIST=\"$(DIST_FOLDER)\" \
	-DCOOLWSD_XML_PATH=\"$(abs_top_builddir)/coolwsd.xml\" \
	-I${top_srcdir}/common -I${top_srcdir}/net -I${top_srcdir}/wsd -I${top_srcdir}/kit \
	-I${top_srcdir} -I${top_srcdir}/test \
	${include_paths}

if !ENABLE_FUZZERS
# These are ordered by how long each takes to run.
# The longest-running tests are put first, the
# fastest tests are last. This reduces the
# total time with parallel runs.
# The time each test takes is logged, looked for
# 'Finished in' in the `make check` output.
# When adding new tests, please maintain order.
all_la_unit_tests = \
	unit-tiletest.la \
	unit-wopi-documentconflict.la \
	unit-wopi-stuck-save.la \
	unit-wopi-save-during-save.la \
	unit-wopi-upload-precondition.la \
	unit-wopi-access-recheck.la \
	unit-wopi-fail-upload.la \
	unit-wopi-fail-upload-no-conflict.la \
	unit-file-plugin.la \
	unit-wopi-file-plugin.la \
	unit-wopi-async-slow.la \
	unit-perf.la \
	unit-wopi-lock.la \
	unit-save-torture.la \
	unit-invalidation.la \
	unit-close.la \
	unit-user-presets.la \
	unit-wopi-watermark.la \
	unit-wopi-comment-avatar.la \
	unit-csp-frame-ancestors.la \
	unit-crash.la \
	unit-integration.la \
	unit-timeout.la \
	unit-reconnect.la \
	unit-reconnect-wopi.la \
	unit-wopi-save-on-exit.la \
	unit-initial-load-fail.la \
	unit-insert-delete.la \
	unit-slidelink.la \
	unit-slidelink-benchmark.la \
	unit-insertfile.la \
	unit-compare-documents-url.la \
	unit-wopi-compare-documents.la \
	unit-wopi-compare-documents-engine.la \
	unit-uno-command.la \
	unit-collab.la \
	unit-collab-protocol.la \
	unit-collab-disabled.la \
	unit-quarantine.la \
	unit-quarantine-convert-to.la \
	unit-quarantine-versions.la \
	unit-quarantine-eviction.la \
	unit-quarantine-protected.la \
	unit-remote-document.la \
	unit-linked-files.la \
	unit-linked-files-moved.la \
	unit-linked-files-status.la \
	unit-linked-files-moved-check.la \
	unit-linked-files-read-only.la \
	unit-linked-files-other-kind.la \
	unit-linked-files-pick.la \
	unit-link-post-disabled.la \
	unit-preview-endpoint.la \
	unit-wopi.la \
	unit-each-view.la \
	unit-copy-paste.la \
	unit-httpws.la \
	unit-load-torture.la \
	unit-load.la \
	unit-wopi-languages.la \
	unit-session.la \
	unit-admin-disabled.la \
	unit-wopi-edge-cases.la \
	unit-socket-failure.la \
	unit-kit-child-session.la \
	unit-vector-primitives.la \
	unit-python-compute.la \
	unit-wopi-fileurl.la \
	unit-cursor.la \
	unit-copy-paste-writer.la \
	unit-convert-csv.la \
	unit-load-dialog-close.la \
	unit-render-shape.la \
	unit-multi-tenant.la \
	unit-large-paste.la \
	unit-join-disconnect.la \
	unit-convert.la \
	unit-convert-limit.la \
	unit-wopi-temp.la \
	unit-wopi-thumbnail-sizes.la \
	unit-wopi-thumbnail-render.la \
	unit-wopi-thumbnails.la \
	unit-wopi-transient-connect-fault.la \
	unit-password-protected.la \
	unit-password-to-modify.la \
	unit-hybrid-pdf.la \
	unit-pdf-password.la \
	unit-calc.la \
	unit-prefork.la \
	unit-landlock.la \
	unit-kit-memory.la \
	unit-kit-stuck.la \
	unit-any-input.la \
	unit-save.la \
	unit-wopi-saveas.la \
	unit-typing.la \
	unit-tiff-load.la \
	unit-synthetic-lok.la \
	unit-paste.la \
	unit-wopi-versionrestore.la \
	unit-oauth.la \
	unit-http.la \
	unit-wopi-renamefile.la \
	unit-render-search-result.la \
	unit-clipboard-close.la \
	unit-media-uri.la \
	unit-proxy.la \
	unit-wasm-proxy.la \
	unit-view-setting-secrets.la \
	unit-wopi-httpredirect.la \
	unit-convert-to-password-protected.la \
	unit-convert-to-time-limit.la \
	unit-bad-doc-load.la \
	unit-mcp.la \
	unit-mcp-service-root.la \
	unit-service-root.la \
	unit-mcp-busy.la \
	unit-hosting.la \
	unit-legacy-uno-api-warning.la \
	unit-legacy-uno-api-warning-suppressed.la \
	unit-bg-download.la \
	unit-bg-export-slides.la \
	unit-bg-export-slides-crash.la
#	unit-admin.la
#	unit-tilecache.la # Empty test.
else
all_la_unit_tests = \
	unit-fuzz.la
endif

check_LTLIBRARIES = ${all_la_unit_tests}

if !ENABLE_FUZZERS
# The shared test helpers, compiled once and linked into each unit-test module.
check_LTLIBRARIES += libtesthelpers.la
libtesthelpers_la_SOURCES = helpers.cpp
# A convenience library: no -rpath, so libtool links it into each module.
libtesthelpers_la_LDFLAGS =
endif

MAGIC_TO_FORCE_SHLIB_CREATION = -rpath /dummy
# In the server build ${PNG_LIBS} / $(ZSTD_LIBS) are the engine's static
# liblibpng.a / libzstd.a (system shared libraries in the Flatpak and Snap
# builds).  The static libpng pulls in zlib symbols, so it must precede
# $(ZLIB_LIBS) on the link line for the linker to resolve them.
AM_LDFLAGS = -module $(MAGIC_TO_FORCE_SHLIB_CREATION) ${PNG_LIBS} $(ZSTD_LIBS) $(ZLIB_LIBS)

# Clang's linker doesn't like -pthread.
if !HAVE_CLANG
AM_CXXFLAGS += -pthread
AM_LDFLAGS += -pthread
endif

if ENABLE_SSL
AM_LDFLAGS += ${OPENSSL_LIBS}
endif

# The test sources are compiled with BUILDING_TESTS defined. The production
# code comes from the gbuild static libraries below and is compiled without it.

AM_CPPFLAGS = -pthread -I$(top_srcdir) -DBUILDING_TESTS -DLOK_ABORT_ON_ASSERTION

test_base_sources = \
	AccountPresetsTests.cpp \
	AIUtilTests.cpp \
	BgSaveWhiteBoxTests.cpp \
	CommandControlTests.cpp \
	ConfigUtilTests.cpp \
	DeckSpecTests.cpp \
	DeltaTests.cpp \
	DocumentMessagesTests.cpp \
	DraftRecoveryTests.cpp \
	DraftStoreTests.cpp \
	EditorFrameMessagesTests.cpp \
	ExtensionsTests.cpp \
	FileServeWhiteBoxTests.cpp \
	HexUtilTests.cpp \
	HostUtilTests.cpp \
	HttpWhiteBoxTests.cpp \
	HyperlinkPolicyTests.cpp \
	JailUtilWhiteBoxTests.cpp \
	KitQueueTests.cpp \
	LoadCommandTests.cpp \
	LoggingWhiteBoxTests.cpp \
	McpServerTests.cpp \
	NetUtilWhiteBoxTests.cpp \
	NumUtilWhiteBoxTests.cpp \
	OomKillsWhiteBoxTests.cpp \
	ProcessWhiteBoxTests.cpp \
	QuarantineWhiteBoxTests.cpp \
	RequestDetailsTests.cpp \
	RotatingTokenTests.cpp \
	SettingsSecretsTests.cpp \
	StringVectorTests.cpp \
	TestGlobals.cpp \
	UriTests.cpp \
	UtilTests.cpp \
	VersionStoreTests.cpp \
	WhiteBoxTests.cpp \
	WopiProofTests.cpp

# The test programs link the production code from the static libraries that gbuild builds for
# coolwsd and coolforkit, the same objects that ship. The libraries refer to each other in both
# directions and the linker searches each archive once, in order, so the list appears twice.
gbuild_libdir = $(ENGINE_BUILDDIR)/workdir/LinkTarget/StaticLibrary
gbuild_test_libs = \
	$(gbuild_libdir)/libwsd.a \
	$(gbuild_libdir)/libforkit.a \
	$(gbuild_libdir)/libshared.a

# The engine's static Poco no longer bundles zlib, so PocoFoundation and
# PocoZip reference the system one and must precede it on the link line.
# libtool moves every -l flag after the object files but keeps their relative
# order, so the $(ZLIB_LIBS) in AM_LDFLAGS ends up ahead of the Poco libraries
# and ld.bfd, which with --as-needed drops a libz.so that nothing needs yet at
# that point, then has nothing left to resolve Poco's deflate/zError against.
# Repeating $(ZLIB_LIBS) after $(POCO_LIBS) is what makes the link work.
#
# This deliberately stays out of AM_LDFLAGS: that is shared with the
# check_LTLIBRARIES below, and those dlopen'ed unit-test modules take Poco from
# the coolwsd process that loads them.  Linking a second, static copy into each
# module would be the ODR violation that configure.ac keeps POCO_LIBS out of
# the global LIBS to avoid.
poco_and_zlib_libs = $(POCO_LIBS) $(ZLIB_LIBS)

test_program_libs = \
	$(gbuild_test_libs) \
	$(gbuild_test_libs) \
	$(top_builddir)/libsimd.a \
	${PNG_LIBS} $(ZSTD_LIBS) \
	$(CPPUNIT_LIBS) \
	$(poco_and_zlib_libs) \
	$(CAP_LIBS)

unithttplib_CPPFLAGS = -I$(top_srcdir) -DBUILDING_TESTS -DSTANDALONE_CPPUNIT -g
unithttplib_SOURCES = TestGlobals.cpp TestStubs.cpp test.cpp HttpRequestTests.cpp helpers.cpp
unithttplib_LDADD = $(test_program_libs)
EXTRA_unithttplib_DEPENDENCIES = $(gbuild_test_libs)

unittest_CPPFLAGS = -I$(top_srcdir) -DBUILDING_TESTS -DSTANDALONE_CPPUNIT -g
unittest_SOURCES = \
	$(test_base_sources) \
	../common/AccountPresets.cpp \
	../common/RecoveredDocuments.cpp \
	../common/UserTemplates.cpp \
	TestStubs.cpp \
	test.cpp

unittest_LDADD = $(test_program_libs)
EXTRA_unittest_DEPENDENCIES = $(gbuild_test_libs)

clienttest_CPPFLAGS = -I$(top_srcdir) -DBUILDING_TESTS -DSTANDALONE_CPPUNIT -g

clienttest_SOURCES = \
	TestGlobals.cpp \
	TestStubs.cpp \
	ClientRequestDispatcherTests.cpp \
	McpDeckTests.cpp \
	McpUploadsTests.cpp \
	SaveErrorsWhiteBoxTests.cpp \
	XcuScrubWhiteBoxTests.cpp \
	test.cpp

clienttest_LDADD = $(test_program_libs)
EXTRA_clienttest_DEPENDENCIES = $(gbuild_test_libs)

# Add SSL dependencies if needed.
if !ENABLE_SSL
unittest_LDADD += -lssl -lcrypto
unithttplib_LDADD += -lssl -lcrypto
clienttest_LDADD += -lssl -lcrypto
endif
if ENABLE_FUZZERS
unit_fuzz_la_SOURCES = UnitFuzz.cpp
unit_fuzz_la_LIBADD = $(CPPUNIT_LIBS)
else

fakesockettest_CPPFLAGS = -g
fakesockettest_SOURCES = fakesockettest.cpp  ../net/FakeSocket.cpp ../common/DummyTraceEventEmitter.cpp ../common/Log-common.cpp ../common/Log-poco.cpp ../common/ProcUtil.cpp ../common/Util.cpp ../common/Util-server.cpp $(util_platform_cpp) ../common/Util-unix.cpp ../common/Globals.cpp
fakesockettest_LDADD = $(CPPUNIT_LIBS) $(poco_and_zlib_libs)

# old-style unit tests - bootstrapped via UnitClient
unit_tiletest_la_SOURCES = UnitClient.cpp TileCacheTests.cpp KitPidHelpers.cpp
unit_tiletest_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_integration_la_SOURCES = UnitClient.cpp integration-http-server.cpp KitPidHelpers.cpp
unit_integration_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_collab_la_SOURCES = UnitClient.cpp CollabEndpointTests.cpp KitPidHelpers.cpp
unit_collab_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_collab_protocol_la_SOURCES = UnitCollabProtocol.cpp
unit_collab_protocol_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_collab_disabled_la_SOURCES = UnitCollabDisabled.cpp
unit_collab_disabled_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_httpws_la_SOURCES = UnitClient.cpp httpwstest.cpp KitPidHelpers.cpp
unit_httpws_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_crash_la_SOURCES = UnitClient.cpp httpcrashtest.cpp KitPidHelpers.cpp
unit_crash_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)

# unit test modules:
unit_http_la_SOURCES = UnitHTTP.cpp
unit_http_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
#unit_admin_la_SOURCES = UnitAdmin.cpp
#unit_admin_la_LIBADD = $(CPPUNIT_LIBS)
unit_typing_la_SOURCES = UnitTyping.cpp
unit_typing_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_copy_paste_la_SOURCES = UnitCopyPaste.cpp
unit_copy_paste_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_clipboard_close_la_SOURCES = UnitClipboardClose.cpp
unit_clipboard_close_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_media_uri_la_SOURCES = UnitMediaURI.cpp
unit_media_uri_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_copy_paste_writer_la_SOURCES = UnitCopyPasteWriter.cpp
unit_copy_paste_writer_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_convert_la_SOURCES = UnitConvert.cpp
unit_convert_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_convert_limit_la_SOURCES = UnitConvertLimit.cpp
unit_convert_limit_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_mcp_la_SOURCES = UnitMcp.cpp
unit_mcp_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_mcp_service_root_la_SOURCES = UnitMcpServiceRoot.cpp
unit_mcp_service_root_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_service_root_la_SOURCES = UnitServiceRoot.cpp
unit_service_root_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_mcp_busy_la_SOURCES = UnitMcpBusy.cpp
unit_mcp_busy_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_convert_csv_la_SOURCES = UnitConvertCSV.cpp
unit_convert_csv_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_convert_to_password_protected_la_SOURCES = UnitConvertToPasswordProtected.cpp
unit_convert_to_password_protected_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_convert_to_time_limit_la_SOURCES = UnitConvertToTimeLimit.cpp
unit_convert_to_time_limit_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_initial_load_fail_la_SOURCES = UnitInitialLoadFail.cpp
unit_initial_load_fail_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_join_disconnect_la_SOURCES = UnitJoinDisconnect.cpp
unit_join_disconnect_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_timeout_la_SOURCES = UnitTimeout.cpp
unit_timeout_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_reconnect_la_SOURCES = UnitReconnect.cpp
unit_reconnect_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_reconnect_wopi_la_SOURCES = UnitReconnectWopi.cpp
unit_reconnect_wopi_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_socket_failure_la_SOURCES = UnitSocketFailure.cpp
unit_socket_failure_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_prefork_la_SOURCES = UnitPrefork.cpp
unit_prefork_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_landlock_la_SOURCES = UnitLandlock.cpp
unit_landlock_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_kit_memory_la_SOURCES = UnitKitMemory.cpp
unit_kit_memory_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_kit_stuck_la_SOURCES = UnitKitStuck.cpp
unit_kit_stuck_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
# unit_tilecache_la_SOURCES = UnitTileCache.cpp
# unit_tilecache_la_LIBADD = $(CPPUNIT_LIBS)
unit_oauth_la_SOURCES = UnitOAuth.cpp
unit_oauth_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_remote_document_la_SOURCES = UnitRemoteDocument.cpp
unit_remote_document_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_la_SOURCES = UnitLinkedFiles.cpp
unit_linked_files_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_moved_la_SOURCES = UnitLinkedFilesMoved.cpp
unit_linked_files_moved_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_status_la_SOURCES = UnitLinkedFilesStatus.cpp
unit_linked_files_status_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_moved_check_la_SOURCES = UnitLinkedFilesMovedCheck.cpp
unit_linked_files_moved_check_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_read_only_la_SOURCES = UnitLinkedFilesReadOnly.cpp
unit_linked_files_read_only_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_other_kind_la_SOURCES = UnitLinkedFilesOtherKind.cpp
unit_linked_files_other_kind_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_linked_files_pick_la_SOURCES = UnitLinkedFilesPick.cpp
unit_linked_files_pick_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_link_post_disabled_la_SOURCES = UnitLinkPostDisabled.cpp
unit_link_post_disabled_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_preview_endpoint_la_SOURCES = UnitPreviewEndpoint.cpp
unit_preview_endpoint_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_la_SOURCES = UnitWOPI.cpp
unit_wopi_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_async_slow_la_SOURCES = UnitWOPISlow.cpp
unit_wopi_async_slow_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_saveas_la_SOURCES = UnitWOPISaveAs.cpp
unit_wopi_saveas_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_edge_cases_la_SOURCES = UnitWopiEdgeCases.cpp
unit_wopi_edge_cases_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_versionrestore_la_SOURCES = UnitWOPIVersionRestore.cpp
unit_wopi_versionrestore_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_documentconflict_la_SOURCES = UnitWOPIDocumentConflict.cpp
unit_wopi_documentconflict_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_save_on_exit_la_SOURCES = UnitWOPISaveOnExit.cpp
unit_wopi_save_on_exit_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_stuck_save_la_SOURCES = UnitWOPIStuckSave.cpp
unit_wopi_stuck_save_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_save_during_save_la_SOURCES = UnitWOPISaveDuringSave.cpp
unit_wopi_save_during_save_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_upload_precondition_la_SOURCES = UnitWOPIUploadPrecondition.cpp
unit_wopi_upload_precondition_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_access_recheck_la_SOURCES = UnitWOPIAccessRecheck.cpp
unit_wopi_access_recheck_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_transient_connect_fault_la_SOURCES = UnitWOPITransientConnectFault.cpp
unit_wopi_transient_connect_fault_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_fail_upload_la_SOURCES = UnitWOPIFailUpload.cpp
unit_wopi_fail_upload_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_fail_upload_no_conflict_la_SOURCES = UnitWOPIFailUploadNoConflict.cpp
unit_wopi_fail_upload_no_conflict_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_file_plugin_la_SOURCES = UnitFilePlugin.cpp
unit_file_plugin_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_file_plugin_la_SOURCES = UnitWOPIFilePlugin.cpp
unit_wopi_file_plugin_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_renamefile_la_SOURCES = UnitWOPIRenameFile.cpp
unit_wopi_renamefile_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_languages_la_SOURCES = UnitWOPILanguages.cpp
unit_wopi_languages_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_lock_la_SOURCES = UnitWOPILock.cpp
unit_wopi_lock_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_watermark_la_SOURCES = UnitWOPIWatermark.cpp
unit_wopi_watermark_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_comment_avatar_la_SOURCES = UnitWopiCommentAvatar.cpp
unit_wopi_comment_avatar_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_csp_frame_ancestors_la_SOURCES = UnitCSPFrameAncestors.cpp
unit_csp_frame_ancestors_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_temp_la_SOURCES = UnitWOPITemplate.cpp
unit_wopi_temp_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_thumbnail_sizes_la_SOURCES = UnitWOPIThumbnailSizes.cpp
unit_wopi_thumbnail_sizes_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_thumbnail_render_la_SOURCES = UnitWOPIThumbnailRender.cpp
unit_wopi_thumbnail_render_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_thumbnails_la_SOURCES = UnitWOPIThumbnails.cpp
unit_wopi_thumbnails_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_fileurl_la_SOURCES = UnitWOPIFileUrl.cpp
unit_wopi_fileurl_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_httpredirect_la_SOURCES = UnitWOPIHttpRedirect.cpp
unit_wopi_httpredirect_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_tiff_load_la_SOURCES = UnitTiffLoad.cpp
unit_tiff_load_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_save_la_SOURCES = UnitSave.cpp
unit_save_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_any_input_la_SOURCES = UnitAnyInput.cpp
unit_any_input_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_kit_child_session_la_SOURCES = UnitKitChildSession.cpp
unit_kit_child_session_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_load_dialog_close_la_SOURCES = UnitLoadDialogClose.cpp
unit_load_dialog_close_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_vector_primitives_la_SOURCES = UnitVectorPrimitives.cpp
unit_vector_primitives_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_python_compute_la_SOURCES = UnitPythonCompute.cpp
unit_python_compute_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_large_paste_la_SOURCES = UnitLargePaste.cpp
unit_large_paste_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_paste_la_SOURCES = UnitPaste.cpp
unit_paste_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_load_torture_la_SOURCES = UnitLoadTorture.cpp
unit_load_torture_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_save_torture_la_SOURCES = UnitSaveTorture.cpp
unit_save_torture_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_bg_download_la_SOURCES = UnitBgDownload.cpp
unit_bg_download_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_bg_export_slides_la_SOURCES = UnitBgExportSlides.cpp
unit_bg_export_slides_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_bg_export_slides_crash_la_SOURCES = UnitBgExportSlidesCrash.cpp
unit_bg_export_slides_crash_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_synthetic_lok_la_SOURCES = UnitSyntheticLok.cpp
unit_synthetic_lok_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_invalidation_la_SOURCES = UnitInvalidation.cpp
unit_invalidation_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_password_protected_la_SOURCES = UnitPasswordProtected.cpp
unit_password_protected_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_password_to_modify_la_SOURCES = UnitPasswordToModify.cpp
unit_password_to_modify_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_hybrid_pdf_la_SOURCES = UnitHybridPDF.cpp
unit_hybrid_pdf_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_pdf_password_la_SOURCES = UnitPDFPassword.cpp
unit_pdf_password_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_render_search_result_la_SOURCES = UnitRenderSearchResult.cpp
unit_render_search_result_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_render_shape_la_SOURCES = UnitRenderShape.cpp
unit_render_shape_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_each_view_la_SOURCES = UnitEachView.cpp
unit_each_view_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_session_la_SOURCES = UnitSession.cpp
unit_session_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_admin_disabled_la_SOURCES = UnitAdminDisabled.cpp
unit_admin_disabled_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_uno_command_la_SOURCES = UnitUNOCommand.cpp
unit_uno_command_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_legacy_uno_api_warning_la_SOURCES = UnitLegacyUnoApiWarning.cpp
unit_legacy_uno_api_warning_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_legacy_uno_api_warning_suppressed_la_SOURCES = UnitLegacyUnoApiWarningSuppressed.cpp
unit_legacy_uno_api_warning_suppressed_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_load_la_SOURCES = UnitLoad.cpp
unit_load_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_cursor_la_SOURCES = UnitCursor.cpp
unit_cursor_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_calc_la_SOURCES = UnitCalc.cpp
unit_calc_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_insert_delete_la_SOURCES = UnitInsertDelete.cpp
unit_insert_delete_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_slidelink_la_SOURCES = UnitSlideLink.cpp
unit_slidelink_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_slidelink_benchmark_la_SOURCES = UnitSlideLinkBenchmark.cpp
unit_slidelink_benchmark_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_insertfile_la_SOURCES = UnitInsertFile.cpp
unit_insertfile_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_compare_documents_url_la_SOURCES = UnitCompareDocumentsUrl.cpp
unit_compare_documents_url_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_compare_documents_la_SOURCES = UnitWOPICompareDocuments.cpp
unit_wopi_compare_documents_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_wopi_compare_documents_engine_la_SOURCES = UnitWOPICompareDocumentsEngine.cpp
unit_wopi_compare_documents_engine_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_close_la_SOURCES = UnitClose.cpp
unit_close_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_bad_doc_load_la_SOURCES = UnitBadDocLoad.cpp
unit_bad_doc_load_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_hosting_la_SOURCES = UnitHosting.cpp
unit_hosting_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_quarantine_la_SOURCES = UnitQuarantine.cpp
unit_quarantine_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_quarantine_convert_to_la_SOURCES = UnitQuarantineConvertTo.cpp
unit_quarantine_convert_to_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_quarantine_versions_la_SOURCES = UnitQuarantineVersions.cpp
unit_quarantine_versions_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_quarantine_eviction_la_SOURCES = UnitQuarantineEviction.cpp
unit_quarantine_eviction_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_quarantine_protected_la_SOURCES = UnitQuarantineProtected.cpp
unit_quarantine_protected_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_multi_tenant_la_SOURCES = UnitMultiTenant.cpp
unit_multi_tenant_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_user_presets_la_SOURCES = UnitUserPresets.cpp
unit_user_presets_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_perf_la_SOURCES = UnitPerf.cpp
unit_perf_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS) $(LIBPFM_LIBS)
unit_proxy_la_SOURCES = UnitProxy.cpp
unit_proxy_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS) $(LIBPFM_LIBS)
unit_wasm_proxy_la_SOURCES = UnitWasmProxy.cpp
unit_wasm_proxy_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
unit_view_setting_secrets_la_SOURCES = UnitViewSettingSecrets.cpp
unit_view_setting_secrets_la_LIBADD = libtesthelpers.la $(CPPUNIT_LIBS)
endif

if HAVE_LO_PATH
SYSTEM_STAMP = @SYSTEMPLATE_PATH@/system_stamp
else
SYSTEM_STAMP =
endif

CLEANUP_COMMAND=if test -s ../coolwsd; then echo "Cleaning up..." && ../coolwsd --disable-cool-user-checking --cleanup --o:logging.level=trace; fi

if HAVE_LO_PATH
if !ENABLE_FUZZERS
check-local:
	@$(CLEANUP_COMMAND)
	@UNITTEST=1 ./fakesockettest 2> test.log || (cat test.log && /bin/false)
	@fc-cache "@LO_PATH@"/share/fonts/truetype
	@$(MAKE) -C $(top_builddir)/browser/integration_tests check-on-free-port
	@echo "Done test check-local"

# unittest and unithttplib are run in all-local (before TESTS).
TESTS = \
	${all_la_unit_tests}

endif
endif

TEST_EXTENSIONS = .la
LA_LOG_DRIVER = ${top_builddir}/test/run_unit.sh
LOG_DRIVER = ${top_builddir}/test/run_unit_standalone.sh

CLEANFILES = test.log PerformanceMetricsSummary.csv
MAINTAINERCLEANFILES = Makefile.in

EXTRA_DIST = data/delta-text.png data/delta-text2.png data/delta-graphic.png data/delta-graphic2.png data/hello.odt data/hello.txt data/embedded_font.odt $(test_SOURCES) $(unittest_SOURCES) run_unit.sh run_unit_standalone.sh

build-tests: ${all_la_unit_tests}
	@echo "All test libraries built."

# compile_commands.json support: collect all test source files.
all_test_la_sources = $(sort $(foreach t,$(all_la_unit_tests),$($(subst -,_,$(basename $(t)))_SOURCES)))

all_test_compiled_sources = $(sort \
	$(test_base_sources) \
	$(unittest_SOURCES) \
	$(unithttplib_SOURCES) \
	$(fakesockettest_SOURCES) \
	$(all_test_la_sources) \
)

TEST_JSON_COMPILE_SRC = $(patsubst %.cpp,%.cmd,$(filter %.cpp,$(all_test_compiled_sources)))

CLANGXX_TEST_COMPILE_FLAGS=clang++ $(DEFS) $(DEFAULT_INCLUDES) $(INCLUDES) \
	$(AM_CPPFLAGS) $(CPPFLAGS) $(AM_CXXFLAGS) $(CXXFLAGS)

JSON_TEST_COMPILE_FLAGS=$(subst ",\",$(subst \,\\,$(CLANGXX_TEST_COMPILE_FLAGS)))

.cpp.cmd:
	@echo -n "{\"directory\":\"$(abs_builddir)\",\"command\":\"" > $@
	@echo -n $(JSON_TEST_COMPILE_FLAGS) >> $@
	@echo -n " -o $(patsubst %.cpp,%.o,$<) -c $<\",\"file\":\"$<\"}" >> $@

compile_commands: $(TEST_JSON_COMPILE_SRC)

check_valgrind: all
	@fc-cache "@LO_PATH@"/share/fonts/truetype
	./run_unit.sh --log-file test.log --trs-file test.trs --valgrind

# Run unittest and unithttplib during the normal build.
if ENABLE_FUZZERS
all-local:
else
all-local: unittest unithttplib clienttest
	@if [ -n "$${COOL_SKIP_UNITTESTS}" ]; then \
	    exit 0; \
	fi; \
	$(MAKE) -C $(abs_top_builddir) systemplate || exit 1; \
	echo; \
	echo "Running build-time unit tests.  For more thorough testing, please run 'make check'."; \
	echo "Test output is in `pwd`/test.log and is displayed on failure."; \
	echo; \
	fc-cache "@LO_PATH@"/share/fonts/truetype; \
	UNITTEST=1 ${top_builddir}/test/clienttest --cert-path ${abs_top_srcdir}/etc 2> test.log || { cat test.log; exit 1; }; \
	UNITTEST=1 ${top_builddir}/test/unittest --cert-path ${abs_top_srcdir}/etc 2> test.log || { cat test.log; exit 1; }; \
	UNITTEST=1 ${top_builddir}/test/unithttplib --cert-path ${abs_top_srcdir}/etc 2> test.log || { cat test.log; exit 1; }; \
	echo "Done test all-local"; \
	$(CLEANUP_COMMAND)
endif

distclean-local:
	rm -rf .deps

.PRECIOUS: $(TEST_LOGS)
