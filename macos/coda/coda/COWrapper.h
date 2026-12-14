/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

@class Document;

@interface COWrapper : NSObject {
}

+ (void)startServer;
+ (void)stopServer;

/**
 * Start the engine in a thread of its own, so the first document opens sooner.
 */
+ (void)startEngine;

/**
 * The values of a command whose answer is the same for every document, as JSON, or an empty
 * string. Waits until the engine has initialised and answered, so call it off the main thread.
 */
+ (NSString *_Nonnull)globalCommandValues:(NSString *_Nonnull)command;

// The file the log is being written to, or nil when it goes to standard error.
+ (NSString *_Nullable)logFilePath;

+ (void)handleHULLOWithDocument:(Document *_Nonnull)document;
+ (void)handleByeWith:(Document *_Nonnull)document NS_SWIFT_NAME(bye(_:));
/**
 * Release this document's connection to the in-process server, leaving the
 * document loaded under its appDocId.
 */
+ (void)detachDocument:(Document *_Nonnull)document NS_SWIFT_NAME(detach(_:));
+ (void)handleMessageWith:(Document *_Nonnull)document message:(NSString *_Nonnull)message;
// Whether CODA's page in an integrator's editor frame may send this message to native code.
+ (bool)isAllowedFromEditorFrame:(NSString *_Nonnull)message NS_SWIFT_NAME(isAllowedFromEditorFrame(_:));
+ (bool)isWithinSite:(NSString *_Nonnull)from to:(NSString *_Nonnull)to NS_SWIFT_NAME(isWithinSite(_:to:));
+ (bool)isEmptyAddress:(NSString *_Nonnull)url NS_SWIFT_NAME(isEmptyAddress(_:));
+ (bool)isWebAddress:(NSString *_Nonnull)url NS_SWIFT_NAME(isWebAddress(_:));
+ (bool)isSignInRequest:(NSString *_Nonnull)url accountOrigin:(NSString *_Nonnull)accountOrigin NS_SWIFT_NAME(isSignInRequest(_:accountOrigin:));
+ (NSArray<NSString *> *_Nonnull)signInProviderLookups:(NSString *_Nonnull)accountOrigin NS_SWIFT_NAME(signInProviderLookups(_:));
+ (NSString *_Nonnull)signInProviderOrigin:(NSString *_Nonnull)reply NS_SWIFT_NAME(signInProviderOrigin(_:));
+ (bool)isPlainExtension:(NSString *_Nonnull)fileExtension NS_SWIFT_NAME(isPlainExtension(_:));
// What a link in a document opens: nil when it is refused, a web or mail address, or the path of a
// local file. reveal is set when that file is to be shown in Finder, not opened.
+ (NSString *_Nullable)linkTarget:(NSString *_Nonnull)address reveal:(BOOL *_Nonnull)reveal NS_SWIFT_NAME(linkTarget(_:reveal:));
+ (NSString *_Nonnull)failurePageScript:(NSString *_Nonnull)title paragraphs:(NSArray<NSString *> *_Nonnull)paragraphs NS_SWIFT_NAME(failurePageScript(title:paragraphs:));
+ (NSString *_Nonnull)editorPageAccessToken:(NSString *_Nonnull)formUrl form:(NSData *_Nonnull)form NS_SWIFT_NAME(editorPageAccessToken(formUrl:form:));
+ (NSString *_Nonnull)editorPageAccessTokenTtl:(NSString *_Nonnull)formUrl form:(NSData *_Nonnull)form NS_SWIFT_NAME(editorPageAccessTokenTtl(formUrl:form:));
// The scripts and names of common/EditorFrameScripts.hpp:
+ (NSString *_Nonnull)clientDocumentLoadingRefusalScript NS_SWIFT_NAME(clientDocumentLoadingRefusalScript());
+ (NSString *_Nonnull)serverEditorFormScript NS_SWIFT_NAME(serverEditorFormScript());
+ (NSString *_Nonnull)blankDocumentScript NS_SWIFT_NAME(blankDocumentScript());
+ (NSString *_Nonnull)serverEditorFragment NS_SWIFT_NAME(serverEditorFragment());
+ (NSString *_Nonnull)disabledReason NS_SWIFT_NAME(disabledReason());
+ (NSString *_Nonnull)unsupportedReason NS_SWIFT_NAME(unsupportedReason());
+ (NSString *_Nonnull)outdatedReason NS_SWIFT_NAME(outdatedReason());
+ (NSString *_Nonnull)switchReason NS_SWIFT_NAME(switchReason());
+ (bool)isServerEditorReason:(NSString *_Nonnull)reason NS_SWIFT_NAME(isServerEditorReason(_:));
// The choices in common/SettingsStorage.hpp not to see a notice about the server's own editor again:
+ (bool)isServerEditorNoticeHidden:(NSString *_Nonnull)reason origin:(NSString *_Nonnull)origin NS_SWIFT_NAME(isServerEditorNoticeHidden(reason:origin:));
+ (void)hideServerEditorNotice:(NSString *_Nonnull)reason origin:(NSString *_Nonnull)origin NS_SWIFT_NAME(hideServerEditorNotice(reason:origin:));
+ (void)saveAsWith:(Document *_Nonnull)document url:(NSString *_Nonnull)url format:(NSString *_Nonnull)format filterOptions:(NSString *_Nullable)filterOptions;
+ (bool)isKitDocumentLoaded:(Document *_Nonnull)document NS_SWIFT_NAME(isKitDocumentLoaded(_:));
// The path on disk of the media file that the document's server side registered under the
// given tag, or nil when this document is not loaded or the tag is not one of its media files.
+ (NSString *_Nullable)embeddedMediaPathWithDocument:(Document *_Nonnull)document
                                                 tag:(NSString *_Nonnull)tag
    NS_SWIFT_NAME(embeddedMediaPath(document:tag:));
+ (BOOL)advertiseClipboard:(NSArray<NSString *> *_Nonnull)mimeTypes;
+ (void)materializeClipboard;

// Record that we just wrote the system pasteboard ourselves, and ask later
// whether that copy is still the one on the pasteboard. Lets a paste reuse the
// engine's full-fidelity in-memory clipboard instead of a serialized round-trip.
+ (void)noteClipboardWritten;
+ (BOOL)pasteboardOwnedByUs;

+ (bool)isBinaryMessage:(const char *_Nonnull)buffer length:(NSInteger)length;
// The first line of a message, cut at 500 bytes, for the log.
+ (NSString *_Nonnull)abbreviatedMessage:(NSString *_Nonnull)message NS_SWIFT_NAME(abbreviatedMessage(_:));

+ (int)generateNewAppDocId;
+ (void)setInEditorFrame:(int)appDocId origin:(NSString *_Nonnull)origin;
// Lets the pastes into the document read the system clipboard for a short time, after the user
// pressed a paste key:
+ (void)allowPlatformPaste:(int)appDocId;
+ (int)fakeSocketSocket;

+ (void)LOG_DBG:(NSString *_Nonnull)message NS_SWIFT_NAME(LOG_DBG(_:));
+ (void)LOG_ERR:(NSString *_Nonnull)message NS_SWIFT_NAME(LOG_ERR(_:));
+ (void)LOG_TRC:(NSString *_Nonnull)message NS_SWIFT_NAME(LOG_TRC(_:));
+ (bool)traceEnabled NS_SWIFT_NAME(traceEnabled());

+ (bool)isRtlLanguage:(NSString *_Nonnull)language;

+ (bool)darkModeWithSystemDefault:(bool)systemDefault NS_SWIFT_NAME(darkMode(systemDefault:));
+ (void)setDarkMode:(bool)value NS_SWIFT_NAME(setDarkMode(_:));

// The zoom of the whole user interface as a percentage, from the Options dialog. Zero means that
// the user has not picked one.
+ (int)uiZoomPercent NS_SWIFT_NAME(uiZoomPercent());
+ (void)setUIZoomPercent:(int)percent NS_SWIFT_NAME(setUIZoomPercent(_:));

// Options dialog (adminIntegratorSettings) native backend. These bridge to the
// shared Desktop:: layer in common/SettingsStorage.cpp, mirroring the Windows
// (CODA.cpp) and Qt (Bridge.cpp) apps.
+ (NSString *_Nonnull)fetchSettingsConfig;
+ (NSString *_Nonnull)fetchSettingsFile:(NSString *_Nonnull)relPath NS_SWIFT_NAME(fetchSettingsFile(_:));
+ (void)uploadSettings:(NSString *_Nonnull)payload NS_SWIFT_NAME(uploadSettings(_:));
+ (void)deleteSettings:(NSString *_Nonnull)relPath NS_SWIFT_NAME(deleteSettings(_:));
// Push the saved view settings (viewsetting.json) into the running document's
// JS so the kit applies them (AI credentials, Zotero, signing cert, ...). Sent
// by the client (main.js) on load via the SYNCSETTINGS message.
+ (void)syncSettingsWith:(Document *_Nonnull)document withSecrets:(BOOL)withSecrets
    NS_SWIFT_NAME(syncSettings(with:withSecrets:));

// The release version, the source revision, and the full copyright line, the
// same values the server reports to the web client.
+ (NSString *_Nonnull)coolwsdVersion;
+ (NSString *_Nonnull)coolwsdVersionHash;
+ (NSString *_Nonnull)copyrightNotice;
// The same version information as JSON, the way the server sends it in its coolserver message.
+ (NSString *_Nonnull)versionInfo;

@end
