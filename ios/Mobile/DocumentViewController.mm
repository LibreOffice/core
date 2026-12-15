// -*- Mode: ObjC; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*-
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#import "config.h"

#import <cstdio>
#import <string>
#import <vector>

#import <objc/message.h>
#import <objc/runtime.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#import <poll.h>
#import <sys/stat.h>

#import "ios.h"
#import "FakeSocket.hpp"
#import "COOLWSD.hpp"
#import "Log.hpp"
#import "MobileApp.hpp"
#import "ProcUtil.hpp"
#import "SigUtil.hpp"
#import "Util.hpp"
#import "CoolURLSchemeHandler.h"

#import <COKit/COKit.hxx>

#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#import "DocumentViewController.h"

@interface DocumentFilePicker : NSObject <UIDocumentPickerDelegate>
@property (copy) void (^completion)(NSURL *url);
@end

@implementation DocumentFilePicker

- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    dispatch_async(dispatch_get_main_queue(), ^{
        id<UIViewControllerTransitionCoordinator> coordinator = controller.transitionCoordinator;
        if (coordinator != nil)
            [coordinator animateAlongsideTransition:nil
                                         completion:^(id<UIViewControllerTransitionCoordinatorContext> context) {
                                             self.completion(urls.firstObject);
                                         }];
        else
            self.completion(urls.firstObject);
    });
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    dispatch_async(dispatch_get_main_queue(), ^{
        id<UIViewControllerTransitionCoordinator> coordinator = controller.transitionCoordinator;
        if (coordinator != nil)
            [coordinator animateAlongsideTransition:nil
                                         completion:^(id<UIViewControllerTransitionCoordinatorContext> context) {
                                             self.completion(nil);
                                         }];
        else
            self.completion(nil);
    });
}

@end

@interface DocumentViewController() <WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler, UIScrollViewDelegate, UIDocumentPickerDelegate, UIFontPickerViewControllerDelegate> {
    int closeNotificationPipeForForwardingThread[2];
    NSURL *downloadAsTmpURL;
    // The picker of the folder that holds the files the document links to, as opposed to the
    // one that exports the document.
    UIDocumentPickerViewController *linkedFolderPicker;
    // A document to open after closing this one
    NSURL *nextDocument;
    DocumentFilePicker *documentFilePicker;
}

@end

// The files a document links to, the chapters of a master document for example, are read where
// they are, in a folder the user chose; the app may read it, also in later sessions, through a
// bookmark.
static NSString *const LinkedFolderBookmarksKey = @"LinkedFolderBookmarks";

static void restoreLinkedFolderAccess()
{
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSArray *bookmarks = [[NSUserDefaults standardUserDefaults] arrayForKey:LinkedFolderBookmarksKey];
        for (NSData *bookmark in bookmarks) {
            BOOL stale = NO;
            NSURL *folder = [NSURL URLByResolvingBookmarkData:bookmark options:0 relativeToURL:nil
                                          bookmarkDataIsStale:&stale error:nil];
            [folder startAccessingSecurityScopedResource];
        }
    });
}

static void rememberLinkedFolder(NSURL *folder)
{
    NSData *bookmark = [folder bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil
                                         relativeToURL:nil error:nil];
    if (!bookmark)
        return;
    // A folder allowed again replaces its bookmark.
    NSString *path = [[folder URLByStandardizingPath] path];
    NSMutableArray *bookmarks = [NSMutableArray array];
    for (NSData *kept in [[NSUserDefaults standardUserDefaults] arrayForKey:LinkedFolderBookmarksKey]) {
        BOOL stale = NO;
        NSURL *keptFolder = [NSURL URLByResolvingBookmarkData:kept options:0 relativeToURL:nil
                                         bookmarkDataIsStale:&stale error:nil];
        if (![[[keptFolder URLByStandardizingPath] path] isEqualToString:path])
            [bookmarks addObject:kept];
    }
    [bookmarks addObject:bookmark];
    [[NSUserDefaults standardUserDefaults] setObject:bookmarks forKey:LinkedFolderBookmarksKey];
}

// The deepest folder that holds all of the given files.
static NSURL *commonFolderOf(NSArray<NSURL *> *files)
{
    if ([files count] == 0)
        return nil;
    NSArray<NSString *> *common = [[files[0] URLByDeletingLastPathComponent] pathComponents];
    for (NSURL *file in files) {
        NSArray<NSString *> *parts = [[file URLByDeletingLastPathComponent] pathComponents];
        NSUInteger count = 0;
        while (count < [common count] && count < [parts count] && [common[count] isEqualToString:parts[count]])
            count++;
        common = [common subarrayWithRange:NSMakeRange(0, count)];
    }
    return [common count] ? [NSURL fileURLWithPathComponents:common] : nil;
}

// From https://gist.github.com/myell0w/d8dfabde43f8da543f9c
static BOOL isExternalKeyboardAttached()
{
    BOOL externalKeyboardAttached = NO;

    @try {
        NSString *keyboardClassName = [@[@"UI", @"Key", @"boa", @"rd", @"Im", @"pl"] componentsJoinedByString:@""];
        Class c = NSClassFromString(keyboardClassName);
        SEL sharedInstanceSEL = NSSelectorFromString(@"sharedInstance");
        if (c == Nil || ![c respondsToSelector:sharedInstanceSEL]) {
            return NO;
        }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        id sharedKeyboardInstance = [c performSelector:sharedInstanceSEL];
#pragma clang diagnostic pop

        if (![sharedKeyboardInstance isKindOfClass:NSClassFromString(keyboardClassName)]) {
            return NO;
        }

        NSString *externalKeyboardSelectorName = [@[@"is", @"InH", @"ardw", @"areK", @"eyb", @"oard", @"Mode"] componentsJoinedByString:@""];
        SEL externalKeyboardSEL = NSSelectorFromString(externalKeyboardSelectorName);
        if (![sharedKeyboardInstance respondsToSelector:externalKeyboardSEL]) {
            return NO;
        }

        externalKeyboardAttached = ((BOOL ( *)(id, SEL))objc_msgSend)(sharedKeyboardInstance, externalKeyboardSEL);
    } @catch(__unused NSException *ex) {
        externalKeyboardAttached = NO;
    }

    return externalKeyboardAttached;
}

@implementation DocumentViewController

static IMP standardImpOfInputAccessoryView = nil;

// The web UI's main background colour (--color-main-background) in its dark and light theme.
static UIColor *mainBackgroundColor(BOOL dark)
{
    if (dark)
        return [UIColor colorWithRed:0x12/255.0 green:0x12/255.0 blue:0x12/255.0 alpha:1.0];
    return [UIColor colorWithRed:0xF8/255.0 green:0xF9/255.0 blue:0xFA/255.0 alpha:1.0];
}

- (void)viewDidLoad {
    [super viewDidLoad];

    WKWebViewConfiguration *configuration = [[WKWebViewConfiguration alloc] init];
    WKUserContentController *userContentController = [[WKUserContentController alloc] init];

    [userContentController addScriptMessageHandler:self name:@"debug"];
    [userContentController addScriptMessageHandler:self name:@"lok"];
    [userContentController addScriptMessageHandler:self name:@"error"];

    configuration.userContentController = userContentController;
    
    CoolURLSchemeHandler * schemeHandler = [[CoolURLSchemeHandler alloc] initWithDocument:self.document];
    [configuration setURLSchemeHandler:schemeHandler forURLScheme:@"cool"];
    self.schemeHandler = (__bridge void*)schemeHandler;
    
    self.webView = [[WKWebView alloc] initWithFrame:CGRectZero configuration:configuration];
    self.webView.translatesAutoresizingMaskIntoConstraints = NO;
    self.webView.allowsLinkPreview = NO;

    // Prevent the WebView from scrolling. Sadly I couldn't figure out how to do it in the JS,
    // so the problem is still there when using Online from Mobile Safari.
    self.webView.scrollView.scrollEnabled = NO;

    // Reenable debugging from Safari
    // The new WKWebView.inspectable property must be set to YES in order
    // for Safari to connect to a debug version of the iOS app whether the
    // app is running on an iOS device or on macOS.
    if (@available(macOS 13.3, iOS 16.4, tvOS 16.4, *)) {
#if ENABLE_DEBUG == 1
        self.webView.inspectable = YES;
#else
        self.webView.inspectable = NO;
#endif
    }

    // Prevent the user from zooming the WebView by assigning ourselves as the delegate, and
    // stopping any zoom attempt in scrollViewWillBeginZooming: below. (The zooming of the document
    // contents is handled fully in JavaScript, the WebView has no knowledge of that.)
    self.webView.scrollView.delegate = self;

    [self.view addSubview:self.webView];

    self.webView.navigationDelegate = self;
    self.webView.UIDelegate = self;

    // Hack for tdf#129380: Don't show the "shortcut bar" if a hardware keyboard is used.

    // From https://inneka.com/programming/objective-c/hide-shortcut-keyboard-bar-for-uiwebview-in-ios-9/
    Class webBrowserClass = NSClassFromString(@"WKContentView");
    Method method = class_getInstanceMethod(webBrowserClass, @selector(inputAccessoryView));

    if (isExternalKeyboardAttached()) {
        IMP newImp = imp_implementationWithBlock(^(id _s) {
                if ([self.webView respondsToSelector:@selector(inputAssistantItem)]) {
                    UITextInputAssistantItem *inputAssistantItem = [self.webView inputAssistantItem];
                    inputAssistantItem.leadingBarButtonGroups = @[];
                    inputAssistantItem.trailingBarButtonGroups = @[];
                }
                return nil;
            });

        IMP oldImp = method_setImplementation(method, newImp);
        if (standardImpOfInputAccessoryView == nil)
            standardImpOfInputAccessoryView = oldImp;
    } else {
        // If the external keyboard has been disconnected, restore the normal behaviour.
        if (standardImpOfInputAccessoryView != nil) {
            method_setImplementation(method, standardImpOfInputAccessoryView);
        }

        // Hack to make the on-screen keyboard pop up more eagerly when focus set to the textarea
        // using JavaScript.

        // From https://stackoverflow.com/questions/32449870/programmatically-focus-on-a-form-in-a-webview-wkwebview/32845699

        static bool doneThisAlready = false;
        if (!doneThisAlready) {
            const char * methodSignature;
            doneThisAlready = true;

            if ([[NSProcessInfo processInfo] isOperatingSystemAtLeastVersion: (NSOperatingSystemVersion){13, 0, 0}]) {
                methodSignature = "_elementDidFocus:userIsInteracting:blurPreviousNode:activityStateChanges:userObject:";
            } else {
                methodSignature = "_elementDidFocus:userIsInteracting:blurPreviousNode:changingActivityState:userObject:";
            }

            // Override that internal method with an own wrapper that always passes the
            // userIsInteracting parameter as TRUE. That will cause the on-screen keyboard to pop up
            // when we call the focus() method on the textarea element in JavaScript.
            SEL selector = sel_getUid(methodSignature);
            Method method = class_getInstanceMethod(webBrowserClass, selector);
            if (method != nil) {
                IMP original = method_getImplementation(method);
                IMP override = imp_implementationWithBlock(^void(id me, void* arg0, BOOL arg1, BOOL arg2, BOOL arg3, id arg4) {
                        ((void (*)(id, SEL, void*, BOOL, BOOL, BOOL, id))original)(me, selector, arg0, TRUE, arg2, arg3, arg4);
                    });
                method_setImplementation(method, override);
            }
        }
    }

    // The web view stops above the home indicator strip. WebKit drops its automatic bottom inset
    // while an editable element is focused, so ending the view at the safe area keeps the layout
    // viewport height the same whatever has focus.
    WKWebView *webViewP = self.webView;
    [NSLayoutConstraint activateConstraints:@[
        [webViewP.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor],
        [webViewP.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor],
        [webViewP.topAnchor constraintEqualToAnchor:self.view.topAnchor],
        [webViewP.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor]
    ]];

    // The root view paints the strip in the web UI's main background colour, so it continues
    // the bottom bar. The web UI starts in the light theme on iOS and reports every later change,
    // so the strip starts light as well.
    self.view.backgroundColor = mainBackgroundColor(NO);

    // Listener for keyboard dismissal. Calc needs to leave the in-cell edit so the
    // keyboard is not immediately reshown by the cursor-visible/resize refocus path
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(keyboardWillHide:)
                                                 name:UIKeyboardWillHideNotification
                                               object:nil];
}

- (void)keyboardWillHide:(NSNotification*)notification
{
    if (self.webView == nil)
        return;

    if (self.view.window == nil || self.presentedViewController != nil)
        return;

    if ([[UIApplication sharedApplication] applicationState] != UIApplicationStateActive)
        return;

    if (isExternalKeyboardAttached())
        return;

    NSString* notifyKeyboardHidden = @"{"
                                      "    if (window.onNativeKeyboardHidden) {"
                                      "        window.onNativeKeyboardHidden();"
                                      "    }"
                                      "}";

    [self.webView evaluateJavaScript:notifyKeyboardHidden
                   completionHandler:^(id _Nullable obj, NSError* _Nullable error) {
                     if (error)
                     {
                         NSString* jsException = error.userInfo[@"WKJavaScriptExceptionMessage"];
                         if (jsException != nil)
                             LOG_ERR("JavaScript exception in onNativeKeyboardHidden: " <<
                                     [jsException UTF8String]);
                     }
                   }];
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];

    // When the user uses the camer to insert a photo, when the camera is displayed, this view is
    // removed. After the photo is taken it is then added back to the hierarchy. Our Document object
    // is still there intact, however, so no need to re-open the document when we re-appear.

    // Check whether the Document object is an already initialised one.
    if (self.document->fakeClientFd >= 0)
        return;

    [self.document openWithCompletionHandler:^(BOOL success) {
        if (success) {
            // Display the content of the document
        } else {
            // Make sure to handle the failed import appropriately, e.g., by presenting an error message to the user.
        }
    }];
}

- (IBAction)dismissDocumentViewController {
    // An open pick is answered and its picker dismissed first, so the dismiss below applies to
    // this controller.
    cancel_filepicker_pick();

    [[NSNotificationCenter defaultCenter] removeObserver:self name:UIKeyboardWillHideNotification object:nil];
    UIViewController *presenter = self.presentingViewController;
    [self dismissViewControllerAnimated:YES completion:^ {
            [self.document closeWithCompletionHandler:^(BOOL success){
                    LOG_TRC("close completion handler gets " << (success?"YES":"NO"));
                    if (self->nextDocument) {
                        UIStoryboard *storyBoard = [UIStoryboard storyboardWithName:@"Main" bundle:nil];
                        DocumentViewController *documentViewController = [storyBoard instantiateViewControllerWithIdentifier:@"DocumentViewController"];
                        documentViewController.document = [[CODocument alloc] initWithFileURL:self->nextDocument];
                        documentViewController.document->fakeClientFd = -1;
                        documentViewController.document->readOnly = false;
                        documentViewController.document.viewController = documentViewController;
                        [presenter presentViewController:documentViewController animated:YES completion:nil];
                    }
                    [self.webView.configuration.userContentController removeScriptMessageHandlerForName:@"debug"];
                    [self.webView.configuration.userContentController removeScriptMessageHandlerForName:@"lok"];
                    [self.webView.configuration.userContentController removeScriptMessageHandlerForName:@"error"];
                    // Don't set webView.configuration.userContentController to
                    // nil as it generates a "nil not allowed" compiler warning
                    [self.webView removeFromSuperview];
                    self.webView = nil;
                    }];
    }];
}

- (void)webView:(WKWebView *)webView didCommitNavigation:(WKNavigation *)navigation {
    LOG_TRC("didCommitNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error {
    LOG_TRC("didFailNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error {
    LOG_TRC("didFailProvisionalNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation {
    LOG_TRC("didFinishNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView didReceiveServerRedirectForProvisionalNavigation:(WKNavigation *)navigation {
    LOG_TRC("didReceiveServerRedirectForProvisionalNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView didStartProvisionalNavigation:(WKNavigation *)navigation {
    LOG_TRC("didStartProvisionalNavigation: " << [[navigation description] UTF8String]);
}

- (void)webView:(WKWebView *)webView decidePolicyForNavigationAction:(WKNavigationAction *)navigationAction decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    LOG_TRC("decidePolicyForNavigationAction: " << [[navigationAction description] UTF8String]);
    decisionHandler(WKNavigationActionPolicyAllow);
}

- (void)webView:(WKWebView *)webView decidePolicyForNavigationResponse:(WKNavigationResponse *)navigationResponse decisionHandler:(void (^)(WKNavigationResponsePolicy))decisionHandler {
    LOG_TRC("decidePolicyForNavigationResponse: " << [[navigationResponse description] UTF8String]);
    decisionHandler(WKNavigationResponsePolicyAllow);
}

- (WKWebView *)webView:(WKWebView *)webView createWebViewWithConfiguration:(WKWebViewConfiguration *)configuration forNavigationAction:(WKNavigationAction *)navigationAction windowFeatures:(WKWindowFeatures *)windowFeatures {
    LOG_TRC("createWebViewWithConfiguration");
    return webView;
}

- (void)webView:(WKWebView *)webView runJavaScriptAlertPanelWithMessage:(NSString *)message initiatedByFrame:(WKFrameInfo *)frame completionHandler:(void (^)(void))completionHandler {
    LOG_TRC("runJavaScriptAlertPanelWithMessage: " << [message UTF8String]);
    //    UIAlertView *alert = [[UIAlertView alloc] initWithTitle:@""
    //                                                    message:message
    //                                                   delegate:nil
    //                                          cancelButtonTitle:nil
    //                                          otherButtonTitles:@"OK", nil];
    //    [alert show];
    completionHandler();
}

- (void)webView:(WKWebView *)webView runJavaScriptConfirmPanelWithMessage:(NSString *)message initiatedByFrame:(WKFrameInfo *)frame completionHandler:(void (^)(BOOL result))completionHandler {
    LOG_TRC("runJavaScriptConfirmPanelWithMessage: " << [message UTF8String]);
    completionHandler(YES);
}

- (void)webView:(WKWebView *)webView runJavaScriptTextInputPanelWithPrompt:(NSString *)prompt defaultText:(NSString *)defaultText initiatedByFrame:(WKFrameInfo *)frame completionHandler:(void (^)(NSString *result))completionHandler {
    LOG_TRC("runJavaScriptTextInputPanelWithPrompt: " << [prompt UTF8String]);
    completionHandler(@"Something happened.");
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView *)webView {
    // Fix issue #5876 by closing the document if the content process dies
    [self bye];
    LOG_ERR("WebContent process terminated! Is closing the document enough?");
}

- (void)userContentController:(WKUserContentController *)userContentController didReceiveScriptMessage:(WKScriptMessage *)message {
    int rc;
    struct pollfd p;

    if ([message.name isEqualToString:@"error"]) {
        LOG_ERR("Error from WebView: " << [message.body UTF8String]);
    } else if ([message.name isEqualToString:@"debug"]) {
        std::cerr << "==> " << [message.body UTF8String] << std::endl;
    } else if ([message.name isEqualToString:@"lok"]) {
        NSString *subBody = [message.body substringToIndex:std::min(100ul, ((NSString*)message.body).length)];
        if (subBody.length < ((NSString*)message.body).length)
            subBody = [subBody stringByAppendingString:@"..."];

        LOG_DBG("To Online: " << [subBody UTF8String]);

#if 0
        static int n = 0;

        if ((n++ % 10) == 0) {
            auto enumerator = [[NSFileManager defaultManager] enumeratorAtPath:NSHomeDirectory()];
            NSString *file;
            long long total = 0;
            while ((file = [enumerator nextObject])) {
                if ([enumerator fileAttributes][NSFileType] == NSFileTypeRegular)
                    total += [[enumerator fileAttributes][NSFileSize] longLongValue];
            }
            NSLog(@"==== Total size of app home directory: %lld", total);
        }
#endif

        if ([message.body isEqualToString:@"HULLO"]) {
            // Now we know that the JS has started completely

            restoreLinkedFolderAccess();

            // Contact the permanently (during app lifetime) listening COOLWSD server
            // "public" socket
            assert(coolwsd_server_socket_fd != -1);
            rc = fakeSocketConnect(self.document->fakeClientFd, coolwsd_server_socket_fd);
            assert(rc != -1);

            // Create a socket pair to notify the below thread when the document has been closed
            fakeSocketPipe2(closeNotificationPipeForForwardingThread);

            // Start another thread to read responses and forward them to the JavaScript
            dispatch_async(dispatch_get_global_queue( DISPATCH_QUEUE_PRIORITY_DEFAULT, 0),
                           ^{
                               ProcUtil::setThreadName("app2js");
                               while (true) {
                                   struct pollfd p[2];
                                   p[0].fd = self.document->fakeClientFd;
                                   p[0].events = POLLIN;
                                   p[1].fd = self->closeNotificationPipeForForwardingThread[1];
                                   p[1].events = POLLIN;
                                   if (fakeSocketPoll(p, 2, -1) > 0) {
                                       if (p[1].revents == POLLIN) {
                                           // The code below handling the "BYE" fake Websocket
                                           // message has closed the other end of the
                                           // closeNotificationPipeForForwardingThread. Let's close
                                           // the other end too just for cleanliness, even if a
                                           // FakeSocket as such is not a system resource so nothing
                                           // is saved by closing it.
                                           fakeSocketClose(self->closeNotificationPipeForForwardingThread[1]);

                                           // Close our end of the fake socket connection to the
                                           // ClientSession thread, so that it terminates
                                           fakeSocketClose(self.document->fakeClientFd);

                                           return;
                                       }
                                       if (p[0].revents == POLLIN) {
                                           ssize_t n = fakeSocketAvailableDataLength(self.document->fakeClientFd);
                                           // I don't want to check for n being -1 here, even if
                                           // that will lead to a crash (std::length_error from the
                                           // below std::vector constructor), as n being -1 is a
                                           // sign of something being wrong elsewhere anyway, and I
                                           // prefer to fix the root cause. Let's see how well this
                                           // works out. See tdf#122543 for such a case.
                                           if (n == 0)
                                               return;
                                           std::vector<char> buf(n);
                                           n = fakeSocketRead(self.document->fakeClientFd, buf.data(), n);
                                           if (n <= 0)
                                               return;
                                           [self.document send2JS:buf.data() length:n];
                                       }
                                   }
                                   else
                                       break;
                               }
                               assert(false);
                           });

            // First we simply send the Online C++ parts the URL and the appDocId. This corresponds
            // to the GET request with Upgrade to WebSocket.
            std::string url([[self.document->copyFileURL absoluteString] UTF8String]);

            // This is read in the code in ClientRequestDispatcher::handleIncomingMessage()
            std::string message(url + " " + std::to_string(self.document->appDocId));
            // We load a working copy from a temp dir, so pass the original file the user
            // opened as a third token. The Online parts forward it to the engine as a
            // document load option, so the relative links of the document, such as the
            // chapters of a master document, are relative to the real location. The URL is
            // percent-encoded (no spaces), so it stays a single token.
            if ([self.document fileURL] != nil)
                message += " " + std::string([[[self.document fileURL] absoluteString] UTF8String]);
            fakeSocketWriteQueue(self.document->fakeClientFd, message.c_str(), message.size());

            return;
        } else if ([message.body isEqualToString:@"BYE"]) {
            LOG_TRC("Document window terminating on JavaScript side. Closing our end of the socket.");

            [self bye];
            return;
        } else if ([message.body isEqualToString:@"SETTINGS"]) {
            [[UIApplication sharedApplication] openURL:[NSURL URLWithString:UIApplicationOpenSettingsURLString]
                                               options:@{}
                                               completionHandler:nil];
            return;
        } else if ([message.body isEqualToString:@"uno .uno:Open"]) {
            NSMutableArray<UTType *> *contentTypes = [NSMutableArray array];
            for (NSDictionary *documentType in [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleDocumentTypes"]) {
                for (NSString *identifier in documentType[@"LSItemContentTypes"]) {
                    UTType *contentType = [UTType typeWithIdentifier:identifier];
                    if (contentType)
                        [contentTypes addObject:contentType];
                }
            }

            UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:contentTypes asCopy:NO];
            documentFilePicker = [[DocumentFilePicker alloc] init];
            documentFilePicker.completion = ^(NSURL *url) {
                self->documentFilePicker = nil;
                if (url) {
                    self->nextDocument = url;
                    [self bye];
                }
            };
            picker.delegate = documentFilePicker;
            [self presentViewController:picker animated:YES completion:nil];
            return;
        } else if ([message.body isEqualToString:@"PRINT"]) {

            // Create the PDF to print. Leave form fields, comments and the
            // password out of the printout, like the browser does when printing
            // to PDF.

            std::string printFile = FileUtil::createRandomTmpDir() + "/print.pdf";
            NSURL *printURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:printFile.c_str()] isDirectory:NO];
            DocumentData::get(self.document->appDocId).loKitDocument->saveAs([[printURL absoluteString] UTF8String], "pdf",
                "{\"ExportFormFields\":{\"type\":\"boolean\",\"value\":\"false\"},"
                "\"ExportNotes\":{\"type\":\"boolean\",\"value\":\"false\"},"
                "\"EncryptFile\":{\"type\":\"boolean\",\"value\":\"false\"}}");

            UIPrintInteractionController *pic = [UIPrintInteractionController sharedPrintController];
            UIPrintInfo *printInfo = [UIPrintInfo printInfo];
            printInfo.outputType = UIPrintInfoOutputGeneral;
            printInfo.orientation = UIPrintInfoOrientationPortrait; // FIXME Check the document?
            printInfo.jobName = @"Document"; // FIXME

            pic.printInfo = printInfo;
            pic.printingItem = printURL;

            [pic presentFromRect:CGRectZero
                          inView:self.webView
                        animated:YES
               completionHandler:^(UIPrintInteractionController *pic, BOOL completed, NSError *error) {
                    LOG_TRC("print completion handler gets " << (completed?"YES":"NO"));
                    std::remove(printFile.c_str());
                }];

            return;
        } else if ([message.body isEqualToString:@"FOCUSIFHWKBD"]) {
            if (isExternalKeyboardAttached()) {
                NSString *hwKeyboardMagic = @"{"
                    "    if (window.MagicToGetHWKeyboardWorking) {"
                    "        window.MagicToGetHWKeyboardWorking();"
                    "    }"
                    "}";
                [self.webView evaluateJavaScript:hwKeyboardMagic
                               completionHandler:^(id _Nullable obj, NSError * _Nullable error)
                     {
                         if (error) {
                             LOG_ERR("Error after " << [hwKeyboardMagic UTF8String] << ": " << [[error localizedDescription] UTF8String]);
                             NSString *jsException = error.userInfo[@"WKJavaScriptExceptionMessage"];
                             if (jsException != nil)
                                 LOG_ERR("JavaScript exception: " << [jsException UTF8String]);
                         }
                     }
                 ];
            }

            return;
        } else if ([message.body hasPrefix:@"SETDARKMODE "]) {
            self.view.backgroundColor =
                mainBackgroundColor([message.body isEqualToString:@"SETDARKMODE true"]);
            return;
        } else if ([message.body hasPrefix:@"GRANTLINKEDFILES "]) {
            // The document links to files outside the folders the app may read. The user is asked
            // for the folder that holds them; the engine then reads them where they are, and their
            // links are updated, which choosing the folder agrees to.
            NSData *json = [[message.body substringFromIndex:[@"GRANTLINKEDFILES " length]]
                               dataUsingEncoding:NSUTF8StringEncoding];
            NSDictionary *object = [NSJSONSerialization JSONObjectWithData:json options:0 error:nil];
            NSMutableArray<NSURL *> *files = [NSMutableArray array];
            for (NSDictionary *link in object[@"links"]) {
                NSURL *url = [NSURL URLWithString:link[@"url"]];
                if ([url isFileURL])
                    [files addObject:url];
            }
            if ([files count] == 0)
                return;
            linkedFolderPicker = [[UIDocumentPickerViewController alloc]
                                    initForOpeningContentTypes:@[UTTypeFolder]];
            linkedFolderPicker.delegate = self;
            linkedFolderPicker.directoryURL = commonFolderOf(files);
            [self presentViewController:linkedFolderPicker animated:YES completion:nil];
            return;
        } else if ([message.body hasPrefix:@"LINKEDFILESREFRESH "]) {
            // The user asked to read the linked files anew. The engine reads them where they are,
            // but a file of a cloud provider, iCloud Drive for example, can be a local copy that is
            // not up to date until it is read through file coordination, which updates it. The
            // links are updated again from the files that come out of that.
            NSData *json = [[message.body substringFromIndex:[@"LINKEDFILESREFRESH " length]]
                               dataUsingEncoding:NSUTF8StringEncoding];
            NSDictionary *object = [NSJSONSerialization JSONObjectWithData:json options:0 error:nil];
            NSMutableArray<NSURL *> *files = [NSMutableArray array];
            for (NSDictionary *link in object[@"links"]) {
                NSURL *url = [NSURL URLWithString:link[@"url"]];
                if ([url isFileURL])
                    [files addObject:url];
            }
            if ([files count] == 0)
                return;
            __weak DocumentViewController *weakSelf = self;
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
                for (NSURL *file in files) {
                    NSError *error = nil;
                    [coordinator coordinateReadingItemAtURL:file
                                                    options:NSFileCoordinatorReadingWithoutChanges
                                                      error:&error
                                                 byAccessor:^(NSURL *) {}];
                    if (error)
                        LOG_WRN("Cannot bring the linked file " << [[file path] UTF8String]
                                << " up to date: " << [[error localizedDescription] UTF8String]);
                }
                dispatch_async(dispatch_get_main_queue(), ^{
                    DocumentViewController *strongSelf = weakSelf;
                    if (!strongSelf || !strongSelf.document)
                        return;
                    const std::string allow = "allowlinkupdate";
                    fakeSocketWriteQueue(strongSelf.document->fakeClientFd, allow.c_str(), allow.size());
                });
            });
            return;
        } else if ([message.body hasPrefix:@"opendoc "]) {
            // Edit of a file a master document links to opens it as a document of its own.
            for (NSString *item in [message.body componentsSeparatedByString:@" "]) {
                if (![item hasPrefix:@"file="])
                    continue;
                NSURL *url = [NSURL URLWithString:[[item substringFromIndex:[@"file=" length]]
                                                      stringByRemovingPercentEncoding]];
                if (![url isFileURL] || ![[NSFileManager defaultManager] fileExistsAtPath:[url path]])
                    return;
                UIStoryboard *storyBoard = [UIStoryboard storyboardWithName:@"Main" bundle:nil];
                DocumentViewController *documentViewController =
                    [storyBoard instantiateViewControllerWithIdentifier:@"DocumentViewController"];
                documentViewController.document = [[CODocument alloc] initWithFileURL:url];
                documentViewController.document->fakeClientFd = -1;
                documentViewController.document->readOnly = false;
                documentViewController.document.viewController = documentViewController;
                [self presentViewController:documentViewController animated:YES completion:nil];
            }
            return;
        } else if ([message.body hasPrefix:@"HYPERLINK"]) {
            NSArray *messageBodyItems = [message.body componentsSeparatedByString:@" "];
            if ([messageBodyItems count] >= 2) {
                NSURL *url = [[NSURL alloc] initWithString:messageBodyItems[1]];
                UIApplication *application = [UIApplication sharedApplication];
                [application openURL:url options:@{} completionHandler:nil];
                return;
            }
        } else if ([message.body isEqualToString:@"FONTPICKER"]) {
            UIFontPickerViewControllerConfiguration *configuration = [[UIFontPickerViewControllerConfiguration alloc] init];
            configuration.includeFaces = NO;
            UIFontPickerViewController *picker = [[UIFontPickerViewController alloc] initWithConfiguration:configuration];
            picker.delegate = self;
            [self presentViewController:picker
                               animated:YES
                             completion:nil];
            return;
        } else if ([message.body hasPrefix:@"downloadas "]) {
            NSArray<NSString*> *messageBodyItems = [message.body componentsSeparatedByString:@" "];
            NSString *format = nil;
            if ([messageBodyItems count] >= 2) {
                for (int i = 1; i < [messageBodyItems count]; i++) {
                    if ([messageBodyItems[i] hasPrefix:@"format="])
                        format = [messageBodyItems[i] substringFromIndex:[@"format=" length]];
                }

                if (format == nil)
                    return;     // Warn?

                // Handle special "direct-" formats
                NSRange range = [format rangeOfString:@"direct-"];
                if (range.location == 0)
                    format = [format substringFromIndex:range.length];

                // First save it in the requested format to a temporary location. First remove any
                // leftover identically named temporary file.

                NSURL *tmpFileDirectory = [[NSFileManager.defaultManager temporaryDirectory] URLByAppendingPathComponent:@"export"];
                if (![NSFileManager.defaultManager createDirectoryAtURL:tmpFileDirectory withIntermediateDirectories:YES attributes:nil error:nil]) {
                    LOG_ERR("Could not create directory " << [[tmpFileDirectory path] UTF8String]);
                    return;
                }
                NSString *tmpFileName = [[[self.document->copyFileURL lastPathComponent] stringByDeletingPathExtension] stringByAppendingString:[@"." stringByAppendingString:format]];
                downloadAsTmpURL = [tmpFileDirectory URLByAppendingPathComponent:tmpFileName];

                std::remove([[downloadAsTmpURL path] UTF8String]);

                DocumentData::get(self.document->appDocId).loKitDocument->saveAs([[downloadAsTmpURL absoluteString] UTF8String], [format UTF8String], nullptr);

                // Then verify that it indeed was saved, and then use an
                // UIDocumentPickerViewController to ask the user where to store the exported
                // document.

                struct stat statBuf;
                if (stat([[downloadAsTmpURL path] UTF8String], &statBuf) == -1) {
                    LOG_ERR("Could apparently not save to '" <<  [[downloadAsTmpURL path] UTF8String] << "'");
                    return;
                }
                UIDocumentPickerViewController *picker =
                    [[UIDocumentPickerViewController alloc] initForExportingURLs:[NSArray arrayWithObject:downloadAsTmpURL] asCopy:YES];
                picker.delegate = self;
                [self presentViewController:picker
                                   animated:YES
                                 completion:nil];
                return;
            }
        }

        const char *buf = [message.body UTF8String];
        fakeSocketWriteQueue(self.document->fakeClientFd, buf, strlen(buf));
    } else {
        LOG_ERR("Unrecognized kind of message received from WebView: " << [message.name UTF8String] << ":" << [message.body UTF8String]);
    }
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    if (controller == linkedFolderPicker) {
        linkedFolderPicker = nil;
        NSURL *folder = [urls firstObject];
        if (folder && [folder startAccessingSecurityScopedResource]) {
            rememberLinkedFolder(folder);
            const std::string allow = "allowlinkupdate";
            fakeSocketWriteQueue(self.document->fakeClientFd, allow.c_str(), allow.size());
        }
        return;
    }
    std::remove([[downloadAsTmpURL path] UTF8String]);
    std::remove([[[downloadAsTmpURL URLByDeletingLastPathComponent] path] UTF8String]);
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    if (controller == linkedFolderPicker) {
        linkedFolderPicker = nil;
        return;
    }
    std::remove([[downloadAsTmpURL path] UTF8String]);
    std::remove([[[downloadAsTmpURL URLByDeletingLastPathComponent] path] UTF8String]);
}

- (void)scrollViewWillBeginZooming:(UIScrollView *)scrollView withView:(UIView *)view {
    scrollView.pinchGestureRecognizer.enabled = NO;
}

- (void)fontPickerViewControllerDidCancel:(UIFontPickerViewController *)viewController {
    // The close button of the picker only tells the delegate, so dismiss the picker here.
    [viewController dismissViewControllerAnimated:YES completion:nil];
}

- (void)fontPickerViewControllerDidPickFont:(UIFontPickerViewController *)viewController {
    // Partial fix #5885 Close the font picker when a font is tapped
    // This matches the behavior of Apple apps such as Pages and Mail.
    [viewController dismissViewControllerAnimated:YES completion:nil];

    // NSLog(@"Picked font: %@", [viewController selectedFontDescriptor]);
    NSDictionary<UIFontDescriptorAttributeName, id> *attribs = [[viewController selectedFontDescriptor] fontAttributes];
    NSString *family = attribs[UIFontDescriptorFamilyAttribute];
    if (family && [family length] > 0) {
        NSString *js = [[@"window.MagicFontNameCallback('" stringByAppendingString:family] stringByAppendingString:@"');"];
        [self.webView evaluateJavaScript:js
                       completionHandler:^(id _Nullable obj, NSError * _Nullable error)
             {
                 if (error) {
                     LOG_ERR("Error after " << [js UTF8String] << ": " << [[error localizedDescription] UTF8String]);
                     NSString *jsException = error.userInfo[@"WKJavaScriptExceptionMessage"];
                     if (jsException != nil)
                         LOG_ERR("JavaScript exception: " << [jsException UTF8String]);
                 }
             }
         ];
    }
}

- (void)bye {
    // Close one end of the socket pair, that will wake up the forwarding thread above
    fakeSocketClose(closeNotificationPipeForForwardingThread[0]);

    // DocumentData::deallocate(self.document->appDocId);

    if (![[NSFileManager defaultManager] removeItemAtURL:self.document->copyFileURL error:nil]) {
        LOG_SYS("Could not remove copy of document at " << [[self.document->copyFileURL path] UTF8String]);
    }

    // The dismissViewControllerAnimated must be done on the main queue.
    dispatch_async(dispatch_get_main_queue(),
                   ^{
                       [self dismissDocumentViewController];
                   });
}

- (void)exportFileURL:(NSURL *)fileURL {
    if (!fileURL || ![fileURL isFileURL])
        return;

    // Verify that a file was successfully exported
    BOOL bIsDir;
    if (![[NSFileManager defaultManager] fileExistsAtPath:[fileURL path] isDirectory:&bIsDir] || bIsDir) {
        LOG_ERR("Could apparently not export '" << [[fileURL path] UTF8String] << "'");
        return;
    }

    downloadAsTmpURL = fileURL;

    // Use a UIDocumentPickerViewController to ask the user where to store
    // the exported document and, when the picker is dismissed, have the
    // picker delete the original file.
    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initForExportingURLs:[NSArray arrayWithObject:fileURL] asCopy:YES];
    picker.delegate = self;
    [self presentViewController:picker animated:YES completion:nil];
}

@end

// vim:set shiftwidth=4 softtabstop=4 expandtab:
