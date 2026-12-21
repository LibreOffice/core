/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

import Cocoa
import UniformTypeIdentifiers
import WebKit

/// A window that shows the integrator's site for one cloud account, as a browser would.
final class CloudAccountWindow: NSWindowController, NSWindowDelegate, WKNavigationDelegate,
                                WKUIDelegate, WKScriptMessageHandler, WKScriptMessageHandlerWithReply,
                                WKDownloadDelegate {
    private static let defaultSize = NSSize(width: 1200, height: 800)
    // CODA's scripts run in this "coda" world. The COOL server's scripts run in WebKit's default
    // page world, which has no access to CODA's message handlers.
    static let world = WKContentWorld.world(name: "coda")
    private static let firstMacOSWithSafariVersion = 26
    private static let safariVersionsAheadOfMacOS = 3
    // WebKit's error code for a navigation that decidePolicyFor cancelled:
    private static let frameLoadInterruptedByPolicyChange = 102

    /// window.bridge calls that native code does not answer yet. They are not engine messages.
    private static let unansweredBridgeCalls: Set<Substring> = [
        "getAllPrefs",
        "setPref"
    ]

    private static var openWindows: [CloudAccountWindow] = []

    // WebKit holds a download's delegate weakly, so a closed window stays here until its
    // downloads end.
    private static var closedWithDownloads: [CloudAccountWindow] = []

    private let accountId: String
    private let webView: WKWebView
    private var integratorOrigin: String?
    private var blockedOrigins: [String: WKContentRuleList] = [:]
    // The origins whose documents open in the server's own editor, with the reason of each:
    private var serverEditorReasons: [String: String] = [:]
    // The notice above the integrator's site, which says why the editor frame shows the server's
    // own editor:
    private let notice = NSStackView()
    private let noticeText = NSTextField(wrappingLabelWithString: "")
    // The space around the notice's text, in points:
    private static let noticeInsets = NSEdgeInsets(top: 8, left: 12, bottom: 8, right: 8)
    private static let noticeCloseWidth: CGFloat = 24
    private let noticeDontShowAgain = NSButton(
        title: NSLocalizedString("Don't show again", comment: "Button under the notice that says why the server's own editor is shown"),
        target: nil, action: nil)
    // Keeps the choice of the user not to see the current notice again:
    private var dontShowNoticeAgain: (() -> Void)?
    private var editorForm: Data?
    private var editorFormUrl: URL?
    private var editorFrameInfo: WKFrameInfo?
    /// The local copy of the document open in the editor frame, edited by the engine.
    private var remoteDocument: Document?

    /// The remote document's name, like "calc.ods".
    private var remoteDocumentName: String?

    // The editor frame asked for the view settings before its document existed:
    private var syncSettingsPending = false

    private var hasShownPage = false

    // A page opened this window, with window.open or a target="_blank" link.
    private var isNewWindow = false

    // A page opened this window empty, and it has no address yet.
    private var openedEmpty = false

    // A text and a busy bar cover the page while it waits, such as for a login.
    private var pageCover: NSView?
    private var coverBusy: NSProgressIndicator?
    private static let coverBusyWidth: CGFloat = 200

    // The logins of the page's requests, asked one at a time. The first one is being asked.
    private var waitingLogins: [(URLProtectionSpace, (URLSession.AuthChallengeDisposition, URLCredential?) -> Void)] = []

    // A sign-in runs in a window that shares this window's cookies. Back on the account's
    // site, that window closes, and its page loads here unless a document is open.
    private var signInWindow: SignInWindow?

    // WebKit does not say whether a navigation is a redirect. A decision during an uncommitted
    // load, from the frame that started it, counts as one, and so does a click during that load.
    private var isLoadingProvisionally = false

    // The account names its sign-in provider through WebFinger or OpenID Connect discovery.
    private var signInProvider: String?
    private var providerLookup: ProviderLookup?

    // A paste key or a Paste menu item that the user picks in this window lets the pastes into the
    // editor frame's document read the system clipboard for a short time (page script cannot send
    // a key press or pick a menu item):
    private var pasteKeyMonitor: Any?
    private var pasteMenuObserver: NSObjectProtocol?

    // A page gets one save dialog at a time, and none for a while after a cancel.
    private var isSaveDialogOpen = false
    private var downloadsPausedUntil = Date.distantPast
    private static let downloadPauseSeconds: TimeInterval = 5

    // A new window whose first load is a download closes once it is saved or cancelled.
    private var closesAfterDownload = false

    // A minimized window is not visible, so a closed one is marked apart.
    private var isClosed = false

    // Each download is written to a temporary file, then moved where the user picked.
    private var downloads: Set<ObjectIdentifier> = []
    private var downloadTargets: [ObjectIdentifier: (URL, URL)] = [:]

    private var webDriverHandle: String?

    static func open(accountId: String, url: URL) {
        if let controller = openWindows.first(where: { $0.accountId == accountId && !$0.isNewWindow }) {
            controller.showWindow(nil)
            return
        }

        let configuration = WKWebViewConfiguration()
        configuration.applicationNameForUserAgent = Self.applicationName

        let controller = CloudAccountWindow(accountId: accountId, integratorOrigin: Self.origin(of: url), configuration: configuration)
        controller.lookUpSignInProvider(thenLoad: url)
        openWindows.append(controller)
        controller.showWindow(nil)
    }

    private init(accountId: String, integratorOrigin: String?, configuration: WKWebViewConfiguration) {
        self.accountId = accountId
        self.integratorOrigin = integratorOrigin

        let window = NSWindow(contentRect: NSRect(origin: .zero, size: Self.defaultSize),
                              styleMask: [.titled, .closable, .resizable, .miniaturizable],
                              backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.title = AppDelegate.getAppName()
        window.center()

        // WebKit gives a new window the user content controller of the window that opened it.
        configuration.userContentController = WKUserContentController()

        // WebKit on macOS lets a page open a window without a click unless this is off.
        configuration.preferences.javaScriptCanOpenWindowsAutomatically = false

        let frameLoaded = WKUserScript(
            source: "window.webkit.messageHandlers.frameLoaded.postMessage(null)",
            injectionTime: .atDocumentEnd,
            forMainFrameOnly: false,
            in: Self.world
        )

        // WebKit tells us when the main page has loaded, but not when an
        // iframe has, so every frame reports the end of its load itself.
        configuration.userContentController.addUserScript(frameLoaded)

        webView = WKWebView(frame: .zero, configuration: configuration)
        ViewController.applyUIZoom(to: webView)
#if DEBUG
        webView.isInspectable = true
#endif

        super.init(window: window)
        window.contentView = makeContent()
        window.delegate = self
        webView.navigationDelegate = self
        webView.uiDelegate = self

        let contentController = webView.configuration.userContentController
        contentController.add(self, contentWorld: Self.world, name: "frameLoaded")
        contentController.addScriptMessageHandler(self, contentWorld: Self.world, name: "lok")
        ViewController.addDiagnosticMessageHandlers(to: contentController, handler: self, world: Self.world)
        webDriverHandle = WebDriverManager.shared.register(webView: webView) { [weak self] in
            self?.editorFrameInfo
        }
        pasteKeyMonitor = NSEvent.addLocalMonitorForEvents(
            matching: .keyDown
        ) { [weak self] event in
            self?.allowPasteOnPasteKey(event)
            return event
        }
        pasteMenuObserver = NotificationCenter.default.addObserver(
            forName: NSMenu.willSendActionNotification, object: nil, queue: nil
        ) { [weak self] notification in
            self?.allowPasteOnPasteMenuItem(notification)
        }
    }

    // Cmd+V, also with Shift or Option (paste and match style):
    private func allowPasteOnPasteKey(_ event: NSEvent) {
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        let isPasteKey = flags.contains(.command) && !flags.contains(.control)
            && event.charactersIgnoringModifiers?.lowercased() == "v"
        if event.window === window && isPasteKey {
            allowPlatformPaste()
        }
    }

    // A menu item that sends a paste action to this window (e.g., Edit > Paste picked with the
    // mouse, which sends no key press):
    private func allowPasteOnPasteMenuItem(_ notification: Notification) {
        guard let item = notification.userInfo?["MenuItem"] as? NSMenuItem,
              NSApp.keyWindow === window
        else {
            return
        }
        let pasteActions = [
            #selector(NSText.paste(_:)), #selector(NSTextView.pasteAsPlainText(_:)),
            #selector(NSTextView.pasteAsRichText(_:)),
        ]
        if let action = item.action, pasteActions.contains(action) {
            allowPlatformPaste()
        }
    }

    private func allowPlatformPaste() {
        if let remoteDocument {
            COWrapper.allowPlatformPaste(remoteDocument.appDocId)
        }
    }

    // Integrators refuse a browser they do not know. Safari always names WebKit 605.1.15.
    fileprivate static var applicationName: String {
        return "Version/\(Self.safariVersion) Safari/605.1.15"
    }

    // Safari updates apart from macOS, so its own bundle has the version WebKit is at.
    private static var safariVersion: String {
        let safari = Bundle(path: "/Applications/Safari.app")
        if let version = safari?.infoDictionary?["CFBundleShortVersionString"] as? String {
            return version
        }

        let macOSVersion = ProcessInfo.processInfo.operatingSystemVersion
        var major = macOSVersion.majorVersion
        // Before macOS 26, Safari's version was 3 higher than the macOS version.
        if major < Self.firstMacOSWithSafariVersion {
            major += Self.safariVersionsAheadOfMacOS
        }

        return "\(major).\(macOSVersion.minorVersion)"
    }

    required init?(coder: NSCoder) {
        fatalError("CloudAccountWindow is created in code only")
    }

    static var openAccountWindows: [NSWindow] {
        return openWindows.compactMap { $0.window }
    }

    static func hasDocument(accountId: String) -> Bool {
        return openWindows.contains { $0.accountId == accountId && $0.remoteDocument != nil }
    }

    private static var appDelegate: AppDelegate? {
        return NSApp.delegate as? AppDelegate
    }

    // The page saves, then sends CLOSE_WINDOW.
    private static let saveAndCloseScript = "window.app.map._saveAndClose()"

    func windowShouldClose(_ sender: NSWindow) -> Bool {
        guard remoteDocument != nil, let editorFrameInfo else {
            return true
        }

        webView.evaluateJavaScript(Self.saveAndCloseScript, in: editorFrameInfo, in: Self.world) { result in
            if case .failure = result {
                COWrapper.LOG_ERR("The editor page was not asked to save")
                self.close()
            }
        }

        return false
    }

    // The integrator's site, below the notice while that shows:
    private func makeContent() -> NSView {
        let closeTitle = NSLocalizedString("Close", comment: "The button that hides the notice that says why the server's own editor is shown")
        let close = NSButton(
            image: NSImage(systemSymbolName: "xmark", accessibilityDescription: closeTitle) ?? NSImage(),
            target: self, action: #selector(hideNotice))
        close.isBordered = false
        close.toolTip = closeTitle
        close.widthAnchor.constraint(equalToConstant: Self.noticeCloseWidth).isActive = true
        noticeDontShowAgain.target = self
        noticeDontShowAgain.action = #selector(hideNoticeAndRemember)
        noticeText.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        noticeText.setContentCompressionResistancePriority(.required, for: .vertical)
        notice.orientation = .horizontal
        notice.alignment = .top
        notice.edgeInsets = Self.noticeInsets
        notice.addArrangedSubview(noticeText)
        notice.addArrangedSubview(noticeDontShowAgain)
        notice.addArrangedSubview(close)
        notice.setHuggingPriority(.defaultHigh, for: .vertical)
        notice.wantsLayer = true
        notice.isHidden = true

        let content = NSStackView(views: [notice, webView])
        content.orientation = .vertical
        content.spacing = 0
        for view in [notice, webView] {
            view.widthAnchor.constraint(equalTo: content.widthAnchor).isActive = true
        }
        webView.setContentHuggingPriority(.defaultLow, for: .vertical)
        return content
    }

    // Shows the text above the integrator's site, until the user closes it:
    private func showNotice(_ text: String, dontShowAgain: @escaping () -> Void) {
        noticeText.stringValue = text
        dontShowNoticeAgain = dontShowAgain
        notice.layer?.backgroundColor = NSColor.systemYellow.withAlphaComponent(0.2).cgColor
        notice.isHidden = false
        fitNoticeText()
    }

    @objc private func hideNotice() {
        notice.isHidden = true
    }

    @objc private func hideNoticeAndRemember() {
        dontShowNoticeAgain?()
        hideNotice()
    }

    // The notice's text wraps at the width that the window leaves it:
    private func fitNoticeText() {
        let width = window?.contentView?.bounds.width ?? Self.defaultSize.width
        noticeText.preferredMaxLayoutWidth = max(
            0,
            width - Self.noticeInsets.left - Self.noticeInsets.right - 2 * notice.spacing
                - noticeDontShowAgain.fittingSize.width - Self.noticeCloseWidth)
    }

    func windowDidResize(_ notification: Notification) {
        fitNoticeText()
    }

    func windowWillClose(_ notification: Notification) {
        let contentController = webView.configuration.userContentController
        contentController.removeScriptMessageHandler(forName: "frameLoaded", contentWorld: Self.world)
        contentController.removeScriptMessageHandler(forName: "lok", contentWorld: Self.world)
        ViewController.removeDiagnosticMessageHandlers(from: contentController, world: Self.world)
        if let pasteKeyMonitor {
            NSEvent.removeMonitor(pasteKeyMonitor)
        }
        if let pasteMenuObserver {
            NotificationCenter.default.removeObserver(pasteMenuObserver)
        }
        closeRemoteDocument()
        providerLookup?.cancel()

        if let signInWindow {
            signInWindow.onClose = nil
            signInWindow.close()
            self.signInWindow = nil
        }

        // WebKit wants an answer to every login, so the waiting ones are cancelled.
        let logins = waitingLogins
        waitingLogins = []
        for (_, answer) in logins {
            answer(.cancelAuthenticationChallenge, nil)
        }

        if let handle = webDriverHandle {
            WebDriverManager.shared.unregister(handle: handle)
            webDriverHandle = nil
        }
        Self.openWindows.removeAll { $0 === self }
        isClosed = true
        closesAfterDownload = false
        if !downloads.isEmpty {
            Self.closedWithDownloads.append(self)
        }

        if Self.openWindows.isEmpty {
            Self.appDelegate?.lastAccountWindowClosed()
        }
    }

    // WebKit fills in frameInfo, so a page cannot pass itself off as another frame.
    private func isEditorFrame(_ frameInfo: WKFrameInfo) -> Bool {
        return !frameInfo.isMainFrame && frameInfo.request.url == editorFormUrl
    }

    // "https://host", with ":port" only when it is not the scheme's default, as a browser writes
    // it. WebKit gives port 0 for the default.
    private static func origin(scheme: String?, host: String?, port: Int?) -> String? {
        guard let scheme = scheme?.lowercased(), let host = host?.lowercased(), !host.isEmpty else {
            return nil
        }

        let isBareIPv6 = host.contains(":") && !host.hasPrefix("[")
        let address = isBareIPv6 ? "[" + host + "]" : host
        let defaultPort = scheme == "https" ? 443 : 80
        guard let port, port != 0, port != defaultPort else {
            return scheme + "://" + address
        }

        return scheme + "://" + address + ":\(port)"
    }

    fileprivate static func origin(of url: URL) -> String? {
        // blob:https://site.example/id has the origin https://site.example.
        if url.scheme == "blob" {
            let inner = URL(string: String(url.absoluteString.dropFirst("blob:".count)))
            return origin(scheme: inner?.scheme, host: inner?.host, port: inner?.port)
        }

        return origin(scheme: url.scheme, host: url.host, port: url.port)
    }

    private static func origin(of securityOrigin: WKSecurityOrigin) -> String? {
        return origin(scheme: securityOrigin.protocol, host: securityOrigin.host, port: securityOrigin.port)
    }

    // comes from WKScriptMessageHandler
    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage) {
        let frameInfo = message.frameInfo
        if !isEditorFrame(frameInfo) {
            COWrapper.LOG_TRC("A frame other than the editor frame loaded")
            return
        }

        COWrapper.LOG_DBG("The editor frame loaded")
        // The frame's earlier page ends together with its document and its pending SYNCSETTINGS
        // (also when that page sent no BYE):
        closeRemoteDocument()
        syncSettingsPending = false

        // Only a page on the form's origin gets CODA's page and the form's token.
        let frameOrigin = Self.origin(of: frameInfo.securityOrigin)
        let formOrigin = editorFormUrl.flatMap { Self.origin(of: $0) }
        if frameOrigin == nil || frameOrigin != formOrigin {
            COWrapper.LOG_ERR("The editor frame was not filled: it is not on the form's origin")
            let reason = NSLocalizedString(
                "The editor frame loaded a page from another site.",
                comment: "Reason in the alert that a document was not opened in a cloud account window"
            )
            showDocumentRefused(reason)
            return
        }

        editorFrameInfo = frameInfo
        fillEditorFrame(frameInfo)
    }

    private func showDocumentRefused(_ reason: String) {
        let title = NSLocalizedString(
            "Document not opened",
            comment: "Title of the alert when a cloud account window does not open a document in its editor frame"
        )
        let format = NSLocalizedString(
            "The document from %@ was not opened.",
            comment: "Alert when a cloud account window does not open a document; %@ is the account's address"
        )
        let text = reason + " " + String(format: format, integratorOrigin ?? Self.noAccountAddress)
        showReason(title: title, text: text)
    }

    // CODA's page goes into the editor frame, unless the server allows no client document loading:
    private func fillEditorFrame(_ frameInfo: WKFrameInfo) {
        guard let editorFormUrl, let editorForm else {
            return
        }

        // A server without client document loading already shows its own editor in the frame (with
        // the notice shown only for its first document in the window):
        if let origin = Self.origin(of: editorFormUrl), serverEditorReasons[origin] != nil {
            COWrapper.LOG_DBG("The server allows no client document loading, so the frame shows the server's own editor")
            return
        }

        hideNotice()
        let script = "return (" + COWrapper.clientDocumentLoadingRefusalScript() + ")(editorUrl)"
        webView.callAsyncJavaScript(
            script,
            arguments: ["editorUrl": editorFormUrl.absoluteString],
            in: frameInfo,
            in: Self.world
        ) { result in
            if case .success(let value) = result, let reason = value as? String {
                self.useServerEditor(reason: reason, editorUrl: editorFormUrl, form: editorForm, in: frameInfo)
            } else if self.editorFormUrl != editorFormUrl {
                COWrapper.LOG_ERR("CODA's page was not put in: another form was posted meanwhile")
            } else {
                let accessToken = COWrapper.editorPageAccessToken(
                    formUrl: editorFormUrl.absoluteString, form: editorForm)
                let accessTokenTtl = COWrapper.editorPageAccessTokenTtl(
                    formUrl: editorFormUrl.absoluteString, form: editorForm)
                self.putCodaPageIn(
                    frameInfo, formUrl: editorFormUrl, accessToken: accessToken,
                    accessTokenTtl: accessTokenTtl)
            }
        }
    }

    // The frame gets the integrator's form posted again, with all of the server's files, for the
    // server's own editor, for one of the reasons in common/EditorFrameScripts.hpp:
    private func useServerEditor(reason: String, editorUrl: URL, form: Data, in frameInfo: WKFrameInfo) {
        guard COWrapper.isServerEditorReason(reason), let origin = Self.origin(of: editorUrl) else {
            COWrapper.LOG_ERR("The server's own editor was refused: an unknown reason")
            return
        }

        // A document that the page switched to the server goes to the server's own editor without a
        // notice, and the next document from that server goes to CODA's page again:
        if reason == COWrapper.switchReason() {
            COWrapper.LOG_DBG("The editor frame's page switched its document to the server, so the frame shows the server's own editor")
        } else {
            COWrapper.LOG_DBG("No client document loading (\(reason)), so the frame shows the server's own editor")
            serverEditorReasons[origin] = reason
            showServerEditorNotice(reason: reason, editorUrl: editorUrl)
        }
        unblockCoolServerFiles(of: editorUrl)
        postServerEditorForm(editorUrl: editorUrl, form: form, in: frameInfo)
    }

    // The frame can hold another page by the time this runs, so the script checks
    // the origin before the form and its token go into the page.
    private func postServerEditorForm(editorUrl: URL, form: Data, in frameInfo: WKFrameInfo) {
        let script = """
            if (location.origin !== formOrigin) {
                return 'refused';
            }

            (\(COWrapper.serverEditorFormScript()))(editorUrl, formOrigin, formBody);
            """
        let arguments = [
            "editorUrl": editorUrl.absoluteString,
            "formBody": String(decoding: form, as: UTF8.self),
            "formOrigin": Self.origin(of: editorUrl) ?? "",
        ]
        webView.callAsyncJavaScript(
            script,
            arguments: arguments,
            in: frameInfo,
            in: Self.world
        ) { result in
            if case .success(let value) = result, value as? String == "refused" {
                COWrapper.LOG_ERR("The form was not posted again: the frame is not on the form's origin")
                let reason = NSLocalizedString(
                    "The editor frame went to another site before the server's editor could start.",
                    comment: "Reason in the alert that a document was not opened in a cloud account window"
                )
                self.showDocumentRefused(reason)
            } else if case .failure = result {
                COWrapper.LOG_ERR("The form was not posted again for the server's own editor")
            }
        }
    }

    // Whether the frame shows the server's own editor for the kept form (with the fragment after a
    // fallback or a switch, or without it for a server that is known to refuse):
    private func showsServerEditor(_ frameInfo: WKFrameInfo) -> Bool {
        guard !frameInfo.isMainFrame, isKeptFormAddress(frameInfo.request.url), let editorFormUrl
        else {
            return false
        }

        if frameInfo.request.url?.fragment == COWrapper.serverEditorFragment() {
            return true
        }
        return Self.origin(of: editorFormUrl).map { serverEditorReasons[$0] != nil } == true
    }

    // Whether the address is that of the kept form, with or without a fragment (compared as text,
    // as the kept address can have a fragment of its own, and characters that URLComponents
    // changes):
    private func isKeptFormAddress(_ url: URL?) -> Bool {
        guard let url, let editorFormUrl else {
            return false
        }

        return Self.beforeFragment(url) == Self.beforeFragment(editorFormUrl)
    }

    private static func beforeFragment(_ url: URL) -> Substring {
        return url.absoluteString.prefix { $0 != "#" }
    }

    private func showServerEditorNotice(reason: String, editorUrl: URL) {
        let origin = Self.origin(of: editorUrl) ?? ""
        if COWrapper.isServerEditorNoticeHidden(reason: reason, origin: origin) {
            return
        }
        let dontShowAgain = { COWrapper.hideServerEditorNotice(reason: reason, origin: origin) }
        let server = editorUrl.host ?? NSLocalizedString("The server", comment: "Stands in for the name of a server that has no host name, in the notices that say why the server's own editor is shown")
        let app = AppDelegate.getAppName()
        // Each notice gets the server's host name as %1$@ and the app's name as %2$@.
        let text: String
        if reason == COWrapper.disabledReason() {
            text = NSLocalizedString("%1$@ does not allow editing in %2$@, so the document is open in the server's own editor. To edit documents from %1$@ in %2$@, ask the server's administrator to allow that (client_document_loading.enable in coolwsd.xml).", comment: "Notice above the server's own editor; %1$@ is the server's host name, %2$@ the name of this app")
        } else if reason == COWrapper.outdatedReason() {
            text = NSLocalizedString("This version of %2$@ is too old to edit documents from %1$@, so the document is open in the server's own editor. To edit documents from %1$@ in %2$@, update your copy of %2$@.", comment: "Notice above the server's own editor; %1$@ is the server's host name, %2$@ the name of this app")
        } else {
            text = NSLocalizedString("%1$@ runs a version of Collabora Office for Web that does not support editing in %2$@, so the document is open in the server's own editor.", comment: "Notice above the server's own editor; %1$@ is the server's host name, %2$@ the name of this app")
        }
        showNotice(String(format: text, server, app), dontShowAgain: dontShowAgain)
    }

    private func showRemoteFailure(_ error: String, in frameInfo: WKFrameInfo) {
        COWrapper.LOG_ERR("The remote bootstrap failed in the editor frame")

        var server = NSLocalizedString("the Collabora Office for Web server", comment: "Stands in for the address of a server that has none, in the message that a document could not be opened from it")
        if let editorFormUrl, let origin = Self.origin(of: editorFormUrl) {
            server = origin
        }

        let title = NSLocalizedString("Cannot open remote document", comment: "Title of the page shown instead of a document that could not be opened from a server")
        let paragraphs = [
            String(format: NSLocalizedString("Could not open the document from %@.", comment: "%@ is the server's address"), server),
            String(format: NSLocalizedString("Details: %@", comment: "%@ is an error message"), error),
        ]

        let script = COWrapper.failurePageScript(title: title, paragraphs: paragraphs)
        webView.evaluateJavaScript(script, in: frameInfo, in: Self.world)
    }

    // comes from WKScriptMessageHandlerWithReply
    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage,
                               replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) {
        if let reply = handleScriptMessage(message, replyHandler: replyHandler) {
            replyHandler(reply.0, reply.1)
        }
    }

    // A nil result means that the reply comes later, through replyHandler:
    private func handleScriptMessage(_ message: WKScriptMessage,
                                     replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) -> (Any?, String?)? {
        if !isEditorFrame(message.frameInfo) {
            COWrapper.LOG_DBG("A message was dropped: it is not from the editor frame")
            return (nil, nil)
        }

        if ViewController.handleDiagnosticMessage(message) {
            return (nil, nil)
        }

        // Only "lok" messages reach this point.
        let body = message.body as? String ?? ""
        if !COWrapper.isAllowedFromEditorFrame(body) {
            return (nil, nil)
        }

        let kind = body.prefix { $0 != " " }
        if kind == "getBundledFile" {
            return (Self.bundledFile(body.dropFirst(kind.count + 1)), nil)
        }

        if kind == "writeRemoteDocFile" {
            return (writeRemoteDocFile(body.dropFirst(kind.count + 1)), nil)
        }

        if Self.unansweredBridgeCalls.contains(kind) {
            COWrapper.LOG_DBG("\(kind) is not answered yet")
            return (nil, nil)
        }

        // The page asks for the server's own editor in the frame, also after it switched its
        // document to the server and so ended the local document:
        if kind == "serverEditor" {
            if let editorFormUrl, let editorForm {
                useServerEditor(
                    reason: String(body.dropFirst(kind.count + 1)), editorUrl: editorFormUrl, form: editorForm,
                    in: message.frameInfo)
            }
            return (nil, nil)
        }

        if kind == "REMOTEBOOTSTRAPFAILED" {
            showRemoteFailure(String(body.dropFirst(kind.count + 1)), in: message.frameInfo)
            return (nil, nil)
        }

        guard let remoteDocument else {
            COWrapper.LOG_DBG("\(kind) came before the document")
            // The page asks for the view settings as it starts, before it fetches its document, so
            // the answer waits for the document:
            if body == "SYNCSETTINGS" {
                syncSettingsPending = true
            }
            return (nil, nil)
        }

        if body == "BYE" {
            closeRemoteDocument()
            return (nil, nil)
        }

        // The alert opens after this reply, so the frame's message is answered first.
        if kind == "REMOTEUNSAVED" {
            let hasUploadPending = body.hasSuffix("uploadpending=1")
            DispatchQueue.main.async {
                self.askToSaveLocally(remoteDocument, hasUploadPending: hasUploadPending)
            }
            return (nil, nil)
        }

        if kind == "readLocalDocBytes" {
            return (localCopyBytes(of: remoteDocument), nil)
        }

        // TODO: Keep a flag while a save is uploading, as Qt does, so closing the window waits for
        // the upload instead of losing it.
        let isSaveReport = kind == "saveCompleted" || kind == "SAVESTARTED" || kind == "SAVECOMPLETED"
            || kind == "SAVEFAILED"
        if isSaveReport {
            return (nil, nil)
        }

        if kind == "CLOSE_CANCELLED" {
            Self.appDelegate?.accountWindowKeptOpen()
            return (nil, nil)
        }

        if kind == "CLOSE_WINDOW" {
            close()
            return (nil, nil)
        }

        // The page edits on the COOL server from now on.
        if kind == "switchToServerMode" {
            closeRemoteDocument()
            return (nil, nil)
        }

        if ViewController.handleFetchAIModels(body, replyHandler: replyHandler) {
            return nil
        }

        if let result = ViewController.handleDocumentMessage(body, document: remoteDocument) {
            return result
        }

        COWrapper.handleMessage(with: remoteDocument, message: body)
        return (nil, nil)
    }

    // The account window stays open when its document closes.
    private func closeRemoteDocument() {
        remoteDocument?.removeWindowController(self)
        remoteDocument?.close()
        remoteDocument = nil
        remoteDocumentName = nil
        window?.title = AppDelegate.getAppName()
    }

    // The editor frame went away. Its unsaved edits, or a save the server does not have yet, are
    // only in the engine, so an alert asks the user to save the document on this computer.
    private func askToSaveLocally(_ document: Document, hasUploadPending: Bool) {
        let hasEdits = document.isModified || hasUploadPending
        guard hasEdits, !isClosed else {
            COWrapper.LOG_DBG("The editor frame went away with nothing to save")
            return
        }

        let alert = NSAlert()
        alert.messageText = NSLocalizedString(
            "Changes not saved",
            comment: "Title of the alert when the editor closed before its changes reached the server"
        )
        alert.informativeText = NSLocalizedString(
            "The document closed before your latest changes could reach the server. They are still here. Save them on this computer, then upload the file to the server.",
            comment: "Alert when the editor closed before its changes reached the server"
        )
        alert.addButton(withTitle: NSLocalizedString("Save Locally...", comment: "Button that saves the document on this computer"))
        alert.runModal()

        // A closed window or another document in it ended this one meanwhile.
        guard !isClosed, remoteDocument === document else {
            COWrapper.LOG_ERR("The edits of a frame that went away were not saved: the document closed")
            return
        }

        COWrapper.LOG_DBG("The editor frame went away with unsaved edits")
        _ = ViewController.handleDocumentMessage("uno .uno:SaveAs", document: document)
    }

    // The title shows the remote document's name, not the name of its temporary copy.
    override func windowTitle(forDocumentDisplayName displayName: String) -> String {
        guard let remoteDocumentName else {
            return AppDelegate.getAppName()
        }

        return AppDelegate.getAppName() + " - " + remoteDocumentName
    }

    // The arguments are a JSON array with the integrator's file name and the bytes in base64.
    private func writeRemoteDocFile(_ arguments: Substring) -> String {
        let parsed = try? JSONSerialization.jsonObject(with: Data(arguments.utf8))
        let values = parsed as? [String] ?? []
        let bytes = values.count == 2 ? Data(base64Encoded: values[1]) : nil
        guard let bytes else {
            COWrapper.LOG_ERR("writeRemoteDocFile has no name and bytes")
            return ""
        }

        // Only the extension is kept, because the engine picks its import filter by it.
        let fileExtension = (values[0] as NSString).pathExtension
        if !COWrapper.isPlainExtension(fileExtension) {
            COWrapper.LOG_ERR("writeRemoteDocFile has a name with no plain extension: \"\(fileExtension)\"")
            return ""
        }

        if !Self.documentExtensions.contains(fileExtension.lowercased()) {
            COWrapper.LOG_ERR("writeRemoteDocFile: extension \(fileExtension) not supported")
            return ""
        }

        guard let editorFrameInfo else {
            COWrapper.LOG_ERR("writeRemoteDocFile has no editor frame")
            return ""
        }

        let document = Document()
        do {
            try document.writeTemporaryCopy(bytes, named: "document." + fileExtension)
        } catch {
            COWrapper.LOG_ERR("writeRemoteDocFile could not write the local copy")
            return ""
        }

        // AppKit sets the type of a document it opens. Without one, NSDocument.fileType asks
        // writableTypes(for:), which asks fileType again leading to a stack overflow.
        let fileType = document.tempFileURL.flatMap { try? NSDocumentController.shared.typeForContents(of: $0) }
        guard let fileType else {
            COWrapper.LOG_ERR("writeRemoteDocFile has a file of no known type")
            return ""
        }

        document.fileType = fileType
        document.connect(webView: webView)
        document.editorFrame = editorFrameInfo
        COWrapper.setInEditorFrame(
            document.appDocId, origin: Self.remoteOrigin(of: editorFrameInfo.securityOrigin))

        remoteDocumentName = values[0]
        // Save As suggests the display name of a document that has no fileURL:
        document.displayName = (values[0] as NSString).deletingPathExtension

        // The document shows its Save As, print and error dialogs on this window.
        document.addWindowController(self)
        remoteDocument = document
        if syncSettingsPending {
            syncSettingsPending = false
            _ = ViewController.handleDocumentMessage("SYNCSETTINGS", document: document)
        }
        return document.tempFileURL?.path ?? ""
    }

    // The engine saves into the local copy, and the page uploads these bytes to the integrator.
    private func localCopyBytes(of document: Document) -> String {
        guard let url = document.tempFileURL, let bytes = try? Data(contentsOf: url) else {
            COWrapper.LOG_ERR("readLocalDocBytes could not read the local copy")
            return ""
        }

        return bytes.base64EncodedString()
    }

    // App declared document extensions, like "odt" or "csv".
    private static let documentExtensions = Set(Document.readableTypes.flatMap {
        UTType($0)?.tags[.filenameExtension] ?? []
    })

    // The arguments are a JSON array with the path, like ["device-desktop.css"].
    private static func bundledFile(_ arguments: Substring) -> String {
        let parsed = try? JSONSerialization.jsonObject(with: Data(arguments.utf8))
        guard let path = (parsed as? [String])?.first else {
            COWrapper.LOG_ERR("getBundledFile has no path")
            return ""
        }

        guard let text = appFile(path) else {
            COWrapper.LOG_DBG("Bundled file not found: \(path)")
            return ""
        }

        return text
    }

    // WebKit cannot reply to a request in place of coolwsd, as WebView2 can, and
    // coolwsd's policy refuses scripts from an app scheme. So CODA's page goes in as text.
    private static let putCodaPageInScript = """
        if (location.origin !== formOrigin) {
            return 'refused';
        }

        window.codaRemotePage = { accessToken, accessTokenTtl };

        const codaPage = new DOMParser().parseFromString(codaHtml, 'text/html');
        const scripts = Array.from(codaPage.scripts, (script) => script.getAttribute('src'));
        const styleLinks = codaPage.querySelectorAll('link[rel="stylesheet"]');
        const styles = Array.from(styleLinks, (link) => link.getAttribute('href'));
        codaPage.querySelectorAll('script, link[rel="stylesheet"]').forEach((element) => element.remove());

        document.documentElement.replaceWith(document.adoptNode(codaPage.documentElement));
        return { scripts, styles };
        """

    // As on Qt and Windows, a path may not leave the app's resources or name a hidden file.
    private static func appFile(_ path: String) -> String? {
        for segment in path.split(separator: "/", omittingEmptySubsequences: false) {
            let isHidden = segment.hasPrefix(".")
            let hasSeparator = segment.contains("\\") || segment.contains(":")
            if segment.isEmpty || isHidden || hasSeparator {
                COWrapper.LOG_ERR("A file from CODA's page was refused: its path leads out of the folder")
                return nil
            }
        }

        guard let resources = Bundle.main.resourceURL else {
            return nil
        }

        return try? String(contentsOf: resources.appendingPathComponent(path), encoding: .utf8)
    }

    private func putCodaPageIn(
        _ frameInfo: WKFrameInfo, formUrl: URL, accessToken: String, accessTokenTtl: String
    ) {
        guard let codaHtml = Self.appFile("cool.html") else {
            COWrapper.LOG_ERR("CODA's page was not put in: the app has no cool.html")
            return
        }

        let formOrigin = Self.origin(of: formUrl) ?? ""
        let arguments = [
            "codaHtml": codaHtml, "accessToken": accessToken, "accessTokenTtl": accessTokenTtl,
            "formOrigin": formOrigin,
        ]
        webView.callAsyncJavaScript(
            Self.putCodaPageInScript,
            arguments: arguments,
            in: frameInfo,
            in: Self.world
        ) { result in
            if case .success(let value) = result, value as? String == "refused" {
                COWrapper.LOG_ERR("CODA's page was not put in: the frame is not on the form's origin")
                let reason = NSLocalizedString(
                    "The editor frame went to another site before CODA's editor could start.",
                    comment: "Reason in the alert that a document was not opened in a cloud account window"
                )
                self.showDocumentRefused(reason)
                return
            }

            guard case .success(let value) = result, let files = value as? [String: [String]] else {
                COWrapper.LOG_ERR("CODA's page was not put in the editor frame")
                return
            }

            COWrapper.LOG_DBG("CODA's page is in the editor frame")
            self.adoptStyleSheets(files["styles"] ?? [], in: frameInfo)
            self.runScripts(files["scripts"] ?? [], in: frameInfo)
        }
    }

    // coolwsd's policy lets images in as data: URLs, so the app's images, about 15 MB, are kept
    // in a map like "images/lc_save.svg": "data:image/svg+xml;base64,...".
    private static let appImages = readAppImages()

    private static func readAppImages() -> [String: String] {
        guard let resources = Bundle.main.resourceURL else {
            return [:]
        }

        let folder = resources.appendingPathComponent("images")
        let mimeTypes = [
            "svg": "image/svg+xml",
            "png": "image/png",
            "gif": "image/gif"
        ]

        let files = FileManager.default.enumerator(
            at: folder,
            includingPropertiesForKeys: nil
        )

        var images: [String: String] = [:]

        while let file = files?.nextObject() as? URL {
            guard let mimeType = mimeTypes[file.pathExtension], let data = try? Data(contentsOf: file) else {
                continue
            }

            let path = String(file.path.dropFirst(resources.path.count + 1))
            images[path] = "data:\(mimeType);base64," + data.base64EncodedString()
        }

        return images
    }

    // coolwsd's policy refuses a <style> element, but not a style sheet made in script.
    private func adoptStyleSheets(_ paths: [String], in frameInfo: WKFrameInfo) {
        var sheets: [String] = []

        for path in paths {
            guard let css = Self.appFile(path) else {
                COWrapper.LOG_DBG("Style sheet not found: \(path)")
                continue
            }

            sheets.append(css)
        }

        // Each url(images/...) in a style sheet would load from coolwsd, so the script replaces it
        // with that image's data: URL from appImages. The quotes around the path are optional.
        let script = """
            window.codaRemotePage.images = images;

            const imageUrl = /url\\((['"]?)(images\\/[^'")]+)\\1\\)/g;
            const withImages = (css) => css.replace(imageUrl, (url, quote, path) =>
                images[path] ? `url("${images[path]}")` : url);

            document.adoptedStyleSheets = sheets.map((css) => {
                const sheet = new CSSStyleSheet();
                sheet.replaceSync(withImages(css));
                return sheet;
            });
            """

        webView.callAsyncJavaScript(
            script,
            arguments: ["sheets": sheets, "images": Self.appImages],
            in: frameInfo,
            in: Self.world
        ) { result in
            if case .failure = result {
                COWrapper.LOG_ERR("CODA's style sheets were not attached in the editor frame")
            }
        }
    }

    private func runScripts(_ paths: [String], in frameInfo: WKFrameInfo) {
        for path in paths {
            guard let source = Self.appFile(path) else {
                COWrapper.LOG_DBG("Script not found: \(path)")
                continue
            }

            // "void 0": the script ends on undefined, which WebKit can pass back.
            // "sourceURL": names the script in the Web Inspector.
            let program = source + "\n;void 0\n//# sourceURL=" + path
            webView.evaluateJavaScript(program, in: frameInfo, in: Self.world) { result in
                if case .failure = result {
                    COWrapper.LOG_ERR("Script failed: \(path)")
                }
            }
        }

        // Both events fired before the editor's scripts ran, so fire them again.
        let pageLoaded = """
            document.dispatchEvent(new Event('DOMContentLoaded'));
            window.dispatchEvent(new Event('load'));
        """
        webView.evaluateJavaScript(pageLoaded, in: frameInfo, in: Self.world)
    }

    func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction,
                 decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        if navigationAction.shouldPerformDownload {
            let sourceOrigin = Self.origin(of: navigationAction.sourceFrame.securityOrigin)
            let isTrusted = isAccountOrEditor(sourceOrigin)
            if !isTrusted {
                COWrapper.LOG_ERR("A download link was refused: it is not on the account's site")
            }

            // A frame from another site can start downloads by itself, so only a click gets a box.
            if !isTrusted && navigationAction.navigationType == .linkActivated {
                showDownloadRefused()
            }

            decisionHandler(isTrusted ? .download : .cancel)
            return
        }

        // A request for a new window has no target frame. Allowing it makes WebKit call
        // createWebViewWith below, which decides where the window opens.
        guard let targetFrame = navigationAction.targetFrame else {
            decisionHandler(.allow)
            return
        }

        if targetFrame.isMainFrame {
            decideMainFrameNavigation(navigationAction, decisionHandler: decisionHandler)
            return
        }

        decideFrameNavigation(navigationAction, decisionHandler: decisionHandler)
    }

    // The account window stays on the integrator's site. A link the user clicks to another site
    // opens in the browser, and anything else that would leave the site is refused.
    private func decideMainFrameNavigation(_ navigationAction: WKNavigationAction,
                                           decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        guard let url = navigationAction.request.url else {
            decisionHandler(.allow)
            return
        }

        if openedEmpty && COWrapper.isEmptyAddress(url.absoluteString) {
            decisionHandler(.allow)
            return
        }

        // The opener wrote a page into this empty window, and a click on it starts this load.
        let source = navigationAction.sourceFrame
        let isMainFrameLoad = source.isMainFrame && source.webView === webView
        let type = navigationAction.navigationType
        let isClick = type == .linkActivated || type == .formSubmitted
        if openedEmpty && isMainFrameLoad && isClick {
            COWrapper.LOG_DBG("A page that the opener wrote into an empty window starts a load")
            hasShownPage = true
            openedEmpty = false
        }

        let targetOrigin = Self.origin(of: url)
        if targetOrigin != nil && targetOrigin == integratorOrigin {
            decisionHandler(.allow)
            return
        }

        var isWithinSite = false
        if let integratorOrigin, let targetOrigin {
            isWithinSite = COWrapper.isWithinSite(integratorOrigin, to: targetOrigin)
        }

        let isSignIn = COWrapper.isSignInRequest(url.absoluteString, accountOrigin: integratorOrigin ?? "")
        let sourceOrigin = Self.origin(of: source.securityOrigin)
        // A page on the account's site starts the first load of a window it opened.
        let isOpenerOnSite = isNewWindow && !hasShownPage && sourceOrigin != nil && sourceOrigin == integratorOrigin
        let isLoadOfThisWindow = isMainFrameLoad || isOpenerOnSite
        // A script or a meta refresh of the shown page that moves it on counts as a redirect too:
        let isPageRedirect = type == .other && isMainFrameLoad
        let isRedirect = isLoadingProvisionally || isPageRedirect
        let isSignInRedirect = isSignIn && !isWithinSite && isRedirect && isLoadOfThisWindow
        let isProvider = signInProvider != nil && targetOrigin == signInProvider
        if isSignInRedirect || isProvider {
            decisionHandler(.cancel)
            COWrapper.LOG_DBG("A sign-in on another site opens in a sign-in window")
            openSignInWindow(url)
            return
        }

        // Before the first page shows, a navigation is a redirect of the account address, or the
        // address that a page gave the window it opened.
        if !hasShownPage {
            if isWithinSite {
                integratorOrigin = targetOrigin
                COWrapper.LOG_DBG("The account address redirects within its site")
                decisionHandler(.allow)
                return
            }

            decisionHandler(.cancel)
            if isNewWindow {
                COWrapper.LOG_DBG("A new window's first address is on another site, so it opens in the browser")
                openInBrowserAndClose(url)
                return
            }

            COWrapper.LOG_ERR("The account window refused: the account address redirects to another site")
            refuseRedirect(to: targetOrigin ?? url.absoluteString)
            return
        }

        decisionHandler(.cancel)
        if navigationAction.navigationType == .linkActivated {
            openInBrowserOrSay(url)
            return
        }

        COWrapper.LOG_ERR("The account window was kept from going to \(targetOrigin ?? "a page with no origin")")
    }

    // A new window that has not shown a page closes after its address goes to the
    // browser, or after a box says why the address did not open.
    private func openInBrowserAndClose(_ url: URL) {
        openInBrowserOrSay(url) {
            DispatchQueue.main.async { self.close() }
        }
    }

    private static let addressNotOpened = NSLocalizedString(
        "Address not opened",
        comment: "Title of the alert when a cloud account window does not open an address in the browser"
    )

    // Only web addresses open in the browser, so for any other the account window says why.
    private func openInBrowserOrSay(_ url: URL, then done: @escaping () -> Void = {}) {
        if Self.openInBrowser(url) {
            done()
            return
        }

        let format = NSLocalizedString(
            "Only web addresses open in the browser. This one starts with \"%@:\".",
            comment: "Alert when a cloud account window does not open an address; %@ is its scheme, such as mailto"
        )
        let text = String(format: format, url.scheme ?? "")
        showReason(title: Self.addressNotOpened, text: text, then: done)
    }

    private static let noAccountAddress = NSLocalizedString(
        "The account address",
        comment: "Used when the account's address cannot be read, in an alert of the account window"
    )

    private func refuseRedirect(to targetOrigin: String) {
        let accountOrigin = integratorOrigin ?? Self.noAccountAddress
        let text = String(format: NSLocalizedString("%1$@ redirected to %2$@, so the account was not opened.", comment: "Alert when a cloud account's address redirects elsewhere; %1$@ is the account's address, %2$@ the address it redirected to"), accountOrigin, targetOrigin)
        closeAccountNotOpened(text)
    }

    private func closeAccountNotOpened(_ text: String) {
        guard let window else {
            close()
            return
        }

        let alert = NSAlert()
        alert.messageText = NSLocalizedString("Account not opened", comment: "Title of the alert when a cloud account's address redirects elsewhere")
        alert.informativeText = text
        alert.beginSheetModal(for: window) { _ in
            self.close()
        }
    }

    // window.open and target="_blank" links: a window on the account's site opens as an account
    // window, as a browser opens a tab. Other web and mail addresses are opened by the system.
    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration,
                 for navigationAction: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
        guard let url = navigationAction.request.url, !COWrapper.isEmptyAddress(url.absoluteString) else {
            return openEmptyWindow(navigationAction, configuration: configuration)
        }

        let targetOrigin = Self.origin(of: url)
        if targetOrigin == nil || targetOrigin != integratorOrigin {
            openInBrowserOrSay(url)
            return nil
        }

        // Until its address loads, a new window holds an empty page that the frame that
        // opened it can write into. So only a frame on the account's site gets one.
        let source = navigationAction.sourceFrame
        let sourceOrigin = Self.origin(of: source.securityOrigin)
        let isFromEditor = editorFormUrl != nil && isEditorFrame(source)
        if isFromEditor || sourceOrigin == nil || sourceOrigin != integratorOrigin {
            COWrapper.LOG_DBG("A new window from a frame on another site opens in the browser")
            openInBrowserOrSay(url)
            return nil
        }

        COWrapper.LOG_DBG("A new window on the account's site opens as an account window")
        return openNewWindow(configuration: configuration, openedEmpty: false)
    }

    private static let windowNotOpened = NSLocalizedString(
        "Window not opened",
        comment: "Title of the alert when a cloud account window refuses a new window"
    )

    // An empty window gets the origin of the frame that opened it, so only a frame on
    // the account's site may open one. CODA's editor, such as its presenter console,
    // is not supported in an account window yet.
    private func openEmptyWindow(_ navigationAction: WKNavigationAction, configuration: WKWebViewConfiguration) -> WKWebView? {
        let source = navigationAction.sourceFrame
        let site = integratorOrigin ?? Self.noAccountAddress
        let isFromEditor = editorFormUrl != nil && isEditorFrame(source)
        if isFromEditor {
            COWrapper.LOG_ERR("An empty window was refused: the editor frame opened it")
            let text = NSLocalizedString("The editor asked to open a window, which a document from %@ cannot open yet.", comment: "Alert when CODA's editor in a cloud account window asks for a new window; %@ is the account's address")
            showReason(title: Self.windowNotOpened, text: String(format: text, site))
            return nil
        }

        let sourceOrigin = Self.origin(of: source.securityOrigin)
        if sourceOrigin == nil || sourceOrigin != integratorOrigin {
            COWrapper.LOG_ERR("An empty window was refused: a frame from another site opened it")
            let text = NSLocalizedString("Content from another site, shown on %@, asked to open a window.", comment: "Alert when a frame from another site asks a cloud account window for a new window; %@ is the account's address")
            showReason(title: Self.windowNotOpened, text: String(format: text, site))
            return nil
        }

        COWrapper.LOG_DBG("An empty window from the account's site opens as an account window")
        return openNewWindow(configuration: configuration, openedEmpty: true)
    }

    // Says why the account window refused or closed something the user asked for.
    private func showReason(title: String, text: String, then done: @escaping () -> Void = {}) {
        guard let window else {
            COWrapper.LOG_ERR("The reason was not shown: the account window has no window")
            done()
            return
        }

        // A page could otherwise queue box after box, and the window could not be used.
        if window.attachedSheet != nil {
            COWrapper.LOG_DBG("The reason was not shown: another box is open")
            done()
            return
        }

        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = title
        alert.informativeText = text
        alert.beginSheetModal(for: window) { _ in
            done()
        }
    }

    private func openNewWindow(configuration: WKWebViewConfiguration, openedEmpty: Bool) -> WKWebView {
        let controller = CloudAccountWindow(accountId: accountId, integratorOrigin: integratorOrigin, configuration: configuration)
        controller.isNewWindow = true
        controller.openedEmpty = openedEmpty
        controller.signInProvider = signInProvider
        Self.openWindows.append(controller)
        controller.showWindow(nil)
        return controller.webView
    }

    // A download from the account's site or the COOL server is saved where the user picks,
    // also as a new window's first load, since the browser lacks the account's session.
    func webView(_ webView: WKWebView, decidePolicyFor navigationResponse: WKNavigationResponse,
                 decisionHandler: @escaping (WKNavigationResponsePolicy) -> Void) {
        if !Self.isDownload(navigationResponse) {
            decisionHandler(.allow)
            return
        }

        let url = navigationResponse.response.url
        let isFirstLoad = navigationResponse.isForMainFrame && isNewWindow && !hasShownPage
        let isWebAddress = COWrapper.isWebAddress(url?.absoluteString ?? "")
        let targetOrigin = url.flatMap { Self.origin(of: $0) }
        let isTrusted = isAccountOrEditor(targetOrigin)
        if let url, isFirstLoad && isWebAddress && !isTrusted {
            decisionHandler(.cancel)
            COWrapper.LOG_DBG("A new window's first load is a download from elsewhere, so it opens in the browser")
            openInBrowserAndClose(url)
            return
        }

        if !isTrusted {
            COWrapper.LOG_ERR("A download was refused: it is not from the account's site or the editor")
            decisionHandler(.cancel)
            if navigationResponse.isForMainFrame {
                showDownloadRefused()
            }
            return
        }

        closesAfterDownload = isFirstLoad
        decisionHandler(.download)
    }

    private func showDownloadRefused() {
        let title = NSLocalizedString(
            "Download not saved",
            comment: "Title of the alert when a cloud account window refuses a download from another site"
        )
        let format = NSLocalizedString(
            "Only downloads from %@ and its COOL server are saved. This one came from another site.",
            comment: "Alert when a cloud account window refuses a download from another site; %@ is the account's address"
        )
        let text = String(format: format, integratorOrigin ?? Self.noAccountAddress)
        showReason(title: title, text: text)
    }

    private func isAccountOrEditor(_ origin: String?) -> Bool {
        let editorOrigin = editorFormUrl.flatMap { Self.origin(of: $0) }
        return origin != nil && (origin == integratorOrigin || origin == editorOrigin)
    }

    // An attachment, or a type that WebKit cannot show.
    fileprivate static func isDownload(_ response: WKNavigationResponse) -> Bool {
        let disposition = (response.response as? HTTPURLResponse)?.value(forHTTPHeaderField: "Content-Disposition") ?? ""
        return disposition.lowercased().hasPrefix("attachment") || !response.canShowMIMEType
    }

    func webView(_ webView: WKWebView, navigationAction: WKNavigationAction, didBecome download: WKDownload) {
        download.delegate = self
        downloads.insert(ObjectIdentifier(download))
    }

    func webView(_ webView: WKWebView, navigationResponse: WKNavigationResponse, didBecome download: WKDownload) {
        download.delegate = self
        downloads.insert(ObjectIdentifier(download))
    }

    // A download is a new request, so an NTLM server asks for the login again.
    func download(_ download: WKDownload, didReceive challenge: URLAuthenticationChallenge,
                  completionHandler: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void) {
        webView(webView, didReceive: challenge, completionHandler: completionHandler)
    }

    func download(_ download: WKDownload, decideDestinationUsing response: URLResponse, suggestedFilename: String,
                  completionHandler: @escaping (URL?) -> Void) {
        if isSaveDialogOpen {
            COWrapper.LOG_ERR("A download was refused: a save dialog is open")
            _ = takeDownloadTarget(download)
            completionHandler(nil)
            closeAfterDownload()
            return
        }

        if Date() < downloadsPausedUntil {
            COWrapper.LOG_ERR("A download was refused: it came soon after a cancelled one")
            _ = takeDownloadTarget(download)
            completionHandler(nil)
            closeAfterDownload()
            return
        }

        guard let window, !isClosed else {
            COWrapper.LOG_ERR("A download was refused: the account window is closed")
            _ = takeDownloadTarget(download)
            completionHandler(nil)
            return
        }

        // The suggested name holds no control or format characters, and no leading dot.
        var name = (suggestedFilename as NSString).lastPathComponent
        name = name.replacingOccurrences(of: "[\\p{Cc}\\p{Cf}]", with: "_", options: .regularExpression)
        name = name.replacingOccurrences(of: "^[.\\s]+", with: "", options: .regularExpression)
        if name.isEmpty {
            name = "download"
        }

        // A new window that is only a download would stay blank, so it says what it waits for.
        if closesAfterDownload {
            let waiting = NSLocalizedString(
                "Downloading %@...",
                comment: "Shown over a new cloud account window that only downloads a file; %@ is the file name"
            )
            coverPage(String(format: waiting, name))
        }

        let panel = NSSavePanel()
        panel.nameFieldStringValue = name
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first

        isSaveDialogOpen = true
        panel.beginSheetModal(for: window) { response in
            self.isSaveDialogOpen = false
            guard response == .OK, let target = panel.url else {
                COWrapper.LOG_DBG("The save dialog of a download was cancelled")
                _ = self.takeDownloadTarget(download)
                self.downloadsPausedUntil = Date() + Self.downloadPauseSeconds
                completionHandler(nil)
                self.closeAfterDownload()
                return
            }

            // WebKit writes to a file that does not exist yet, and a failed download keeps the
            // file that the user chose to replace.
            let temporary = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            self.downloadTargets[ObjectIdentifier(download)] = (temporary, target)
            COWrapper.LOG_DBG("A download is saved where the user picked")
            self.coverBusy?.isHidden = false
            completionHandler(temporary)
        }
    }

    func downloadDidFinish(_ download: WKDownload) {
        guard let (temporary, target) = takeDownloadTarget(download) else {
            COWrapper.LOG_ERR("A download finished without a place to save it")
            closeAfterDownload()
            return
        }

        // replaceItemAt keeps the old file when it fails, and the box then says so.
        do {
            if FileManager.default.fileExists(atPath: target.path) {
                _ = try FileManager.default.replaceItemAt(target, withItemAt: temporary)
            } else {
                try FileManager.default.moveItem(at: temporary, to: target)
            }

            COWrapper.LOG_DBG("A download was saved")
            closeAfterDownload()
        } catch {
            COWrapper.LOG_ERR("A download was not saved to the chosen file: error \((error as NSError).code)")
            try? FileManager.default.removeItem(at: temporary)
            showDownloadFailed(target.lastPathComponent, error: error)
        }
    }

    func download(_ download: WKDownload, didFailWithError error: Error, resumeData: Data?) {
        let paths = takeDownloadTarget(download)
        let nsError = error as NSError
        let isCancelled = nsError.domain == NSURLErrorDomain && nsError.code == NSURLErrorCancelled
        if let (temporary, _) = paths {
            try? FileManager.default.removeItem(at: temporary)
        }

        if isCancelled {
            COWrapper.LOG_DBG("A download was cancelled")
            closeAfterDownload()
            return
        }

        guard let (_, target) = paths else {
            COWrapper.LOG_ERR("A download failed before it had a place: error \(nsError.code)")
            closeAfterDownload()
            return
        }

        COWrapper.LOG_ERR("A download failed: error \(nsError.code)")
        showDownloadFailed(target.lastPathComponent, error: error)
    }

    // A closed window stays in memory only until its last download ends.
    private func takeDownloadTarget(_ download: WKDownload) -> (URL, URL)? {
        let paths = downloadTargets.removeValue(forKey: ObjectIdentifier(download))
        downloads.remove(ObjectIdentifier(download))
        if downloads.isEmpty {
            Self.closedWithDownloads.removeAll { $0 === self }
        }

        return paths
    }

    // A new window that was only a download closes once the user dismissed the box.
    private func showDownloadFailed(_ name: String, error: Error) {
        if isClosed {
            COWrapper.LOG_DBG("The failed download was not shown: its window is closed")
            closeAfterDownload()
            return
        }

        let title = NSLocalizedString(
            "Download failed",
            comment: "Title of the alert when a download from a cloud account window fails"
        )
        let format = NSLocalizedString(
            "%1$@ could not be downloaded. %2$@",
            comment: "Alert when a download from a cloud account window fails; %1$@ is the file name, %2$@ the reason macOS gives"
        )
        let text = String(format: format, name, error.localizedDescription)
        showReason(title: title, text: text, then: closeAfterDownload)
    }

    private func closeAfterDownload() {
        if !closesAfterDownload {
            return
        }

        closesAfterDownload = false

        // A window from window.open('') closes only when nothing was written into it by now.
        if openedEmpty {
            let script = COWrapper.blankDocumentScript()
            webView.evaluateJavaScript(script, in: nil, in: Self.world) { [weak self] result in
                guard let self else {
                    return
                }
                guard case .success(let isBlank) = result, isBlank as? Bool == true else {
                    // The window stays with what the page wrote into it.
                    self.removePageCover()
                    return
                }
                COWrapper.LOG_DBG("An empty new window closes after its download")
                self.close()
            }
            return
        }

        COWrapper.LOG_DBG("A new window whose first load was a download closes")
        close()
    }

    // As in a browser, only a window that a page opened closes on window.close.
    func webViewDidClose(_ webView: WKWebView) {
        if !isNewWindow {
            COWrapper.LOG_DBG("window.close was ignored: no page opened this window")
            return
        }

        COWrapper.LOG_DBG("A new window closes on window.close")
        window?.performClose(nil)
    }

    func webView(_ webView: WKWebView, didStartProvisionalNavigation navigation: WKNavigation!) {
        isLoadingProvisionally = true
    }

    func webView(_ webView: WKWebView, didCommit navigation: WKNavigation!) {
        isLoadingProvisionally = false
        if COWrapper.isEmptyAddress(webView.url?.absoluteString ?? "") {
            return
        }

        hasShownPage = true
        openedEmpty = false
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        removePageCover()
    }

    func webView(
        _ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!,
        withError error: Error)
    {
        isLoadingProvisionally = false
        removePageCover()
        reportFailedLoad(error)
    }

    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) {
        removePageCover()
        reportFailedLoad(error)
    }

    private func reportFailedLoad(_ error: Error) {
        let nsError = error as NSError
        if nsError.domain == NSURLErrorDomain && nsError.code == NSURLErrorCancelled {
            return
        }
        if nsError.domain == "WebKitErrorDomain"
            && nsError.code == Self.frameLoadInterruptedByPolicyChange
        {
            return
        }
        COWrapper.LOG_ERR("The account window could not load a page: \(nsError)")
        guard let window else {
            return
        }
        // A window that has not shown a page yet closes once the error is dismissed:
        NSAlert(error: error).beginSheetModal(for: window) { _ in
            if !self.hasShownPage {
                self.close()
            }
        }
    }

    private static let loginMethods: Set<String> = [
        NSURLAuthenticationMethodHTTPBasic,
        NSURLAuthenticationMethodHTTPDigest,
        NSURLAuthenticationMethodNTLM,
    ]

    // Asks for a user name and password when the account's server wants them, as a browser does.
    func webView(_ webView: WKWebView, didReceive challenge: URLAuthenticationChallenge, completionHandler: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void) {
        let space = challenge.protectionSpace
        let isLogin = Self.loginMethods.contains(space.authenticationMethod)
        if !isLogin || space.isProxy() {
            completionHandler(.performDefaultHandling, nil)
            return
        }

        let origin = Self.origin(scheme: space.protocol, host: space.host, port: space.port)
        if origin == nil || origin != integratorOrigin {
            COWrapper.LOG_ERR("A login was refused: the request is not on the account's site")
            completionHandler(.cancelAuthenticationChallenge, nil)
            return
        }

        waitingLogins.append((space, completionHandler))
        if waitingLogins.count == 1 {
            askLogin(space)
        }
    }

    private static let loginFieldSize = NSSize(width: 260, height: 24)
    private static let loginFieldSpacing: CGFloat = 8

    private func askLogin(_ space: URLProtectionSpace) {
        guard let window else {
            COWrapper.LOG_ERR("A login was not asked: the account window has no window")
            answerLogin(.cancelAuthenticationChallenge, nil)
            return
        }

        // The first page stays empty until the login is done, so the window says what it waits for.
        if !hasShownPage {
            let waiting = NSLocalizedString(
                "Signing in to %@...",
                comment: "Shown over a cloud account window while it waits for a login; %@ is the server's host name"
            )
            coverPage(String(format: waiting, space.host))
        }

        let format = NSLocalizedString(
            "%@ asks for a user name and password.",
            comment: "Text of the dialog that asks for a login; %@ is the server's host name"
        )
        var question = String(format: format, space.host)
        if space.protocol != "https" {
            let notSecure = NSLocalizedString(
                "Not secure: the connection is not encrypted.",
                comment: "In the dialog that asks for a login over http"
            )
            question += "\n" + notSecure
        }

        let size = Self.loginFieldSize
        let userNameOrigin = NSPoint(x: 0, y: size.height + Self.loginFieldSpacing)
        let userName = NSTextField(frame: NSRect(origin: userNameOrigin, size: size))
        let password = NSSecureTextField(frame: NSRect(origin: .zero, size: size))
        userName.placeholderString = NSLocalizedString(
            "User name",
            comment: "Field in the dialog that asks for a login"
        )
        password.placeholderString = NSLocalizedString(
            "Password",
            comment: "Field in the dialog that asks for a login"
        )

        let fieldsHeight = 2 * size.height + Self.loginFieldSpacing
        let fields = NSView(frame: NSRect(x: 0, y: 0, width: size.width, height: fieldsHeight))
        fields.addSubview(userName)
        fields.addSubview(password)

        let alert = NSAlert()
        alert.messageText = question
        alert.accessoryView = fields
        let ok = NSLocalizedString("OK", comment: "Button of the dialog that asks for a login")
        let cancel = NSLocalizedString("Cancel", comment: "Button of the dialog that asks for a login")
        alert.addButton(withTitle: ok)
        alert.addButton(withTitle: cancel)
        alert.window.initialFirstResponder = userName

        alert.beginSheetModal(for: window) { response in
            if response != .alertFirstButtonReturn {
                COWrapper.LOG_DBG("A login was cancelled by the user")
                self.answerLogin(.cancelAuthenticationChallenge, nil)
                return
            }

            let credential = URLCredential(
                user: userName.stringValue,
                password: password.stringValue,
                persistence: .forSession
            )
            self.answerLogin(.useCredential, credential)
        }
    }

    // A Cancel before the account opens closes the window, which cancels the waiting logins.
    private func answerLogin(_ disposition: URLSession.AuthChallengeDisposition, _ credential: URLCredential?) {
        guard !waitingLogins.isEmpty else {
            COWrapper.LOG_DBG("A login was answered after its window closed")
            return
        }

        let (space, answer) = waitingLogins.removeFirst()
        answer(disposition, credential)

        // A login for the same protection space takes the same answer, so the user types it once.
        while disposition == .useCredential, let (next, nextAnswer) = waitingLogins.first, next == space {
            waitingLogins.removeFirst()
            nextAnswer(disposition, credential)
        }

        // After a login for the first page, the cover stays until that page's load ends.
        let isLoadingAfterLogin = disposition == .useCredential && !hasShownPage && webView.isLoading
        if isLoadingAfterLogin {
            coverBusy?.isHidden = false
        } else {
            removePageCover()
        }

        let isCancelled = disposition == .cancelAuthenticationChallenge
        if isCancelled && !hasShownPage {
            closeAfterCancelledSignIn()
            return
        }

        if let (next, _) = waitingLogins.first {
            askLogin(next)
        }
    }

    private func coverPage(_ waiting: String) {
        if pageCover != nil {
            coverBusy?.isHidden = true
            return
        }

        guard let content = window?.contentView else {
            COWrapper.LOG_ERR("The page cover was not shown: the account window has no content")
            return
        }

        let text = NSTextField(labelWithString: waiting)
        let busy = NSProgressIndicator()
        busy.style = .bar
        busy.isIndeterminate = true
        busy.isHidden = true
        busy.startAnimation(nil)
        busy.widthAnchor.constraint(equalToConstant: Self.coverBusyWidth).isActive = true

        // A hidden bar keeps its space, so the text does not move when the bar shows.
        let lines = NSStackView(views: [text, busy])
        lines.orientation = .vertical
        lines.detachesHiddenViews = false

        let cover = NSBox()
        cover.boxType = .custom
        cover.borderWidth = 0
        cover.fillColor = .windowBackgroundColor
        cover.contentView = NSView()
        cover.contentView?.addSubview(lines)
        cover.translatesAutoresizingMaskIntoConstraints = false
        lines.translatesAutoresizingMaskIntoConstraints = false
        content.addSubview(cover)

        NSLayoutConstraint.activate([
            cover.leadingAnchor.constraint(equalTo: webView.leadingAnchor),
            cover.trailingAnchor.constraint(equalTo: webView.trailingAnchor),
            cover.topAnchor.constraint(equalTo: webView.topAnchor),
            cover.bottomAnchor.constraint(equalTo: webView.bottomAnchor),
            lines.centerXAnchor.constraint(equalTo: cover.centerXAnchor),
            lines.centerYAnchor.constraint(equalTo: cover.centerYAnchor),
        ])

        pageCover = cover
        coverBusy = busy
    }

    private func removePageCover() {
        pageCover?.removeFromSuperview()
        pageCover = nil
        coverBusy = nil
    }

    // The first page loads once the account has named its sign-in provider, as a page such as
    // OpenCloud's starts a sign-in as soon as it loads.
    private func lookUpSignInProvider(thenLoad url: URL) {
        guard let integratorOrigin else {
            COWrapper.LOG_ERR("The account's sign-in provider was not asked for: the account has no origin")
            webView.load(URLRequest(url: url))
            return
        }

        let lookup = ProviderLookup(accountOrigin: integratorOrigin) { [weak self] provider in
            guard let self else {
                return
            }

            self.providerLookup = nil
            self.signInProvider = provider
            self.webView.load(URLRequest(url: url))
        }

        providerLookup = lookup
        lookup.start()
    }

    private func openSignInWindow(_ url: URL) {
        if let signInWindow {
            COWrapper.LOG_DBG("A sign-in window is open, so it comes to the front")
            signInWindow.showWindow(nil)
            return
        }

        guard let integratorOrigin else {
            COWrapper.LOG_ERR("A sign-in window was not opened: the account has no origin")
            return
        }

        let frame = window?.frame ?? NSRect(origin: .zero, size: Self.defaultSize)
        let signIn = SignInWindow(accountOrigin: integratorOrigin, frame: frame)
        signIn.onLoad = { [weak self] url in self?.finishSignIn(url) }
        signIn.onClose = { [weak self] in self?.cancelSignIn() }
        signInWindow = signIn

        COWrapper.LOG_DBG("A sign-in window opens")
        signIn.load(url)
        signIn.showWindow(nil)
    }

    private func finishSignIn(_ url: URL) {
        let target = Self.origin(of: url)
        guard let integratorOrigin, let target, COWrapper.isWithinSite(integratorOrigin, to: target) else {
            return
        }

        // After this, closing the sign-in window cancels nothing.
        signInWindow?.onClose = nil
        signInWindow?.close()
        signInWindow = nil

        // Loading would replace the page and the editor frame in it, with the document's
        // unsaved edits.
        if remoteDocument != nil {
            COWrapper.LOG_DBG("The sign-in is done, and the page with the open document stays")
            return
        }

        self.integratorOrigin = target
        COWrapper.LOG_DBG("The sign-in is done, so its page loads in the account window")
        webView.load(URLRequest(url: url))
    }

    private func cancelSignIn() {
        signInWindow = nil
        if hasShownPage {
            COWrapper.LOG_DBG("The sign-in window was closed before the sign-in was done")
            let title = NSLocalizedString(
                "Not signed in",
                comment: "Title of the alert when the user closes the sign-in window of a cloud account"
            )
            let format = NSLocalizedString(
                "The sign-in to %@ was cancelled.",
                comment: "Alert when the user closes a sign-in window after the cloud account opened; %@ is the account's address"
            )
            let text = String(format: format, integratorOrigin ?? Self.noAccountAddress)
            showReason(title: title, text: text)
            return
        }

        COWrapper.LOG_DBG("The sign-in was cancelled before the account opened")
        closeAfterCancelledSignIn()
    }

    // The window would stay empty, so it closes. Only a window that no page opened says why.
    private func closeAfterCancelledSignIn() {
        if isNewWindow {
            COWrapper.LOG_DBG("A new window closes after its login or sign-in was cancelled")
            close()
            return
        }

        let origin = integratorOrigin ?? Self.noAccountAddress
        let format = NSLocalizedString(
            "The sign-in to %@ was cancelled, so the account was not opened.",
            comment: "Alert when the user cancels a sign-in before the cloud account opens; %@ is the account's address"
        )
        let text = String(format: format, origin)
        closeAccountNotOpened(text)
    }

    @discardableResult
    fileprivate static func openInBrowser(_ url: URL) -> Bool {
        guard url.scheme == "http" || url.scheme == "https" || url.scheme == "mailto" else {
            COWrapper.LOG_ERR("A link was not opened: URL scheme \(url.scheme ?? "none") not supported")
            return false
        }

        NSWorkspace.shared.open(url)
        return true
    }

    // The integrator opens a document by posting a form with the token and settings into the
    // iframe that holds the editor. WebKit gives us the form's body here, and we keep a copy.
    private func decideFrameNavigation(_ navigationAction: WKNavigationAction,
                                       decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        let request = navigationAction.request
        guard let url = request.url else {
            decisionHandler(.allow)
            return
        }

        let isPost = request.httpMethod == "POST"
        let isEditorPage = url.path.hasSuffix("/cool.html")

        // A reload of the server's own editor gets the kept form posted again (as WebKit reloads
        // the frame with a GET, which carries no access token):
        if navigationAction.navigationType == .reload && !isPost && isEditorPage,
           let frame = navigationAction.targetFrame, showsServerEditor(frame), let editorFormUrl,
           let editorForm
        {
            COWrapper.LOG_DBG("The server's own editor reloads, so its form is posted again")
            decisionHandler(.cancel)
            postServerEditorForm(editorUrl: editorFormUrl, form: editorForm, in: frame)
            return
        }

        if !isPost || !isEditorPage {
            decisionHandler(.allow)
            return
        }

        // The editor frame gets the integrator's form posted again for the server's own editor:
        let source = navigationAction.sourceFrame
        if url.fragment == COWrapper.serverEditorFragment() && isKeptFormAddress(url)
            && !source.isMainFrame && isKeptFormAddress(source.request.url)
        {
            decisionHandler(.allow)
            return
        }

        // Only the integrator's pages open an editor.
        let posterOrigin = Self.origin(of: navigationAction.sourceFrame.securityOrigin)
        if posterOrigin == nil || posterOrigin != integratorOrigin {
            COWrapper.LOG_ERR("An editor form was refused: it came from \(posterOrigin ?? "no origin")")
            decisionHandler(.cancel)
            return
        }

        // A server without client document loading shows its own editor, with all of its files:
        if let origin = Self.origin(of: url), serverEditorReasons[origin] != nil {
            decisionHandler(.allow)
        } else {
            blockCoolServerFiles(of: url) { decisionHandler(.allow) }
        }

        guard let form = request.httpBody else {
            COWrapper.LOG_DBG("No form was kept: the form posted into an editor frame has no body")
            return
        }

        editorForm = form
        editorFormUrl = url
        COWrapper.LOG_DBG("Kept the \(form.count)-byte form posted into an editor frame")
    }

    // CODA puts its own editor into the iframe, so coolwsd's scripts, style sheets, images and
    // fonts must not load there. WebKit checks these rules before it looks in its caches, so
    // cached copies are refused too. A worker's script counts as "other", not "script".
    // Fetches and WebSockets stay open, for /cool/collab, and so do its images of the users.
    private func blockCoolServerFiles(of url: URL, then proceed: @escaping () -> Void) {
        guard let origin = Self.coolServerOrigin(of: url) else {
            COWrapper.LOG_ERR("coolwsd's files were not blocked: the editor's address has no host")
            proceed()
            return
        }

        if blockedOrigins[origin] != nil {
            proceed()
            return
        }

        let originPattern = "^" + NSRegularExpression.escapedPattern(for: origin + "/")
        let trigger: [String: Any] = [
            "url-filter": originPattern,
            "resource-type": ["script", "style-sheet", "image", "font", "other"],
        ]

        // The avatars of the other users come from coolwsd, which keeps a copy of each, under
        // /cool/collab/avatar after the service root, if any. A later rule overrides the earlier.
        let avatarTrigger: [String: Any] = [
            "url-filter": originPattern + ".*cool/collab/avatar\\?",
            "resource-type": ["image"],
        ]

        let rules = [
            ["trigger": trigger, "action": ["type": "block"]],
            ["trigger": avatarTrigger, "action": ["type": "ignore-previous-rules"]],
        ]
        let json = String(data: try! JSONSerialization.data(withJSONObject: rules), encoding: .utf8)!

        // The navigation waits for the rules, so they are in place before the iframe loads.
        let store = WKContentRuleListStore.default()!
        let identifier = "CoolServerFiles " + origin
        store.compileContentRuleList(forIdentifier: identifier, encodedContentRuleList: json) { list, _ in
            defer { proceed() }
            guard let list else {
                COWrapper.LOG_ERR("coolwsd's files were not blocked: the content rules did not compile")
                return
            }

            self.webView.configuration.userContentController.add(list)
            self.blockedOrigins[origin] = list
        }
    }

    // The origin as a URL, with the host of an IPv6 address in brackets and the port only when it
    // is not the default one:
    private static func remoteOrigin(of securityOrigin: WKSecurityOrigin) -> String {
        let host = securityOrigin.host.contains(":")
            ? "[\(securityOrigin.host)]"
            : securityOrigin.host
        let port = securityOrigin.port == 0 ? "" : ":\(securityOrigin.port)"
        return securityOrigin.protocol + "://" + host + port
    }

    // The origin that the rules for coolwsd's files at the address are for:
    private static func coolServerOrigin(of url: URL) -> String? {
        guard let scheme = url.scheme, let host = url.host else {
            return nil
        }

        var origin = scheme + "://" + host
        if let port = url.port {
            origin += ":\(port)"
        }
        return origin
    }

    private func unblockCoolServerFiles(of url: URL) {
        guard let origin = Self.coolServerOrigin(of: url), let list = blockedOrigins[origin] else {
            return
        }

        webView.configuration.userContentController.remove(list)
        blockedOrigins[origin] = nil
    }
}

/// A window for a sign-in through another site, such as an identity provider. It shares the
/// account window's cookies, and runs none of CODA's scripts.
private final class SignInWindow: NSWindowController, NSWindowDelegate, WKNavigationDelegate, WKUIDelegate {
    private let accountOrigin: String
    private let webView: WKWebView

    // They report each page that loads in the window, and the window's close by the user.
    var onLoad: ((URL) -> Void)?
    var onClose: (() -> Void)?

    init(accountOrigin: String, frame: NSRect) {
        self.accountOrigin = accountOrigin

        let configuration = WKWebViewConfiguration()
        configuration.websiteDataStore = .default()
        configuration.applicationNameForUserAgent = CloudAccountWindow.applicationName
        configuration.preferences.javaScriptCanOpenWindowsAutomatically = false
        webView = WKWebView(frame: .zero, configuration: configuration)
        ViewController.applyUIZoom(to: webView)

        let style: NSWindow.StyleMask = [.titled, .closable, .resizable, .miniaturizable]
        let contentRect = NSWindow.contentRect(forFrameRect: frame, styleMask: style)
        let window = NSWindow(contentRect: contentRect, styleMask: style, backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false

        super.init(window: window)
        window.contentView = webView
        window.delegate = self
        webView.navigationDelegate = self
        webView.uiDelegate = self
    }

    required init?(coder: NSCoder) {
        fatalError("init(coder:) is not used")
    }

    func load(_ url: URL) {
        webView.load(URLRequest(url: url))
    }

    func windowWillClose(_ notification: Notification) {
        onClose?()
    }

    // The sign-in stays on https, apart from the account's address.
    func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction,
                 decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        guard let url = navigationAction.request.url, navigationAction.targetFrame?.isMainFrame == true else {
            decisionHandler(.allow)
            return
        }

        let isHttps = url.scheme == "https"
        let isAccountOrigin = CloudAccountWindow.origin(of: url) == accountOrigin
        if isHttps || isAccountOrigin {
            decisionHandler(.allow)
            return
        }

        COWrapper.LOG_ERR("The sign-in window refused an address that is neither https nor the account's")
        decisionHandler(.cancel)
    }

    func webView(_ webView: WKWebView, didCommit navigation: WKNavigation!) {
        let host = webView.url?.host ?? ""
        window?.title = String(format: NSLocalizedString("Sign in - %@", comment: "Title of the window for a sign-in at another site; %@ is the site's host name"), host)
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        if let url = webView.url {
            onLoad?(url)
        }
    }

    // A sign-in needs no downloads, so they are refused.
    func webView(_ webView: WKWebView, decidePolicyFor navigationResponse: WKNavigationResponse,
                 decisionHandler: @escaping (WKNavigationResponsePolicy) -> Void) {
        if !CloudAccountWindow.isDownload(navigationResponse) {
            decisionHandler(.allow)
            return
        }

        COWrapper.LOG_ERR("The sign-in window refused a download")
        decisionHandler(.cancel)
    }

    func webView(_ webView: WKWebView, requestMediaCapturePermissionFor origin: WKSecurityOrigin,
                 initiatedByFrame frame: WKFrameInfo, type: WKMediaCaptureType,
                 decisionHandler: @escaping (WKPermissionDecision) -> Void) {
        COWrapper.LOG_ERR("The sign-in window refused a page's request for the camera or microphone")
        decisionHandler(.deny)
    }

    // A link or window.open on the provider's pages, such as a help page, opens in the browser.
    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration,
                 for navigationAction: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
        if let url = navigationAction.request.url {
            CloudAccountWindow.openInBrowser(url)
        }

        return nil
    }
}

/// Asks an account for its sign-in provider, through WebFinger and the OpenID Connect discovery
/// document, and hands over the provider's origin from the first reply that names one.
private final class ProviderLookup: NSObject, URLSessionDataDelegate {
    // The longest wait for data from a lookup, and the longest a lookup may take. The lookups
    // start together, so the first page waits 20 s at most.
    private static let timeoutSeconds: TimeInterval = 10
    private static let deadlineSeconds: TimeInterval = 20

    // The largest reply taken. A discovery document is about 2 to 5 KB.
    private static let maxReplyBytes = 64 * 1024

    private let accountOrigin: String
    private let onDone: (String?) -> Void
    private var session: URLSession?
    private var tasks: [URLSessionDataTask] = []

    // The replies so far, by task. A reply that is not a 200 within the limits is dropped.
    private var replies: [Int: Data] = [:]
    private var finishedCount = 0
    private var isCancelled = false

    init(accountOrigin: String, onDone: @escaping (String?) -> Void) {
        self.accountOrigin = accountOrigin
        self.onDone = onDone
    }

    func start() {
        let configuration = URLSessionConfiguration.ephemeral
        configuration.timeoutIntervalForRequest = Self.timeoutSeconds
        configuration.timeoutIntervalForResource = Self.deadlineSeconds
        let session = URLSession(configuration: configuration, delegate: self, delegateQueue: .main)
        self.session = session

        for address in COWrapper.signInProviderLookups(accountOrigin) {
            guard let url = URL(string: address) else {
                COWrapper.LOG_ERR("A sign-in provider lookup was not sent: its address is not valid")
                continue
            }

            let task = session.dataTask(with: url)
            tasks.append(task)
            replies[task.taskIdentifier] = Data()
        }

        if tasks.isEmpty {
            COWrapper.LOG_ERR("The account's sign-in provider cannot be asked for")
            finish(nil)
            return
        }

        for task in tasks {
            task.resume()
        }
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        let target = request.url.flatMap { CloudAccountWindow.origin(of: $0) } ?? ""
        if COWrapper.isWithinSite(accountOrigin, to: target) {
            completionHandler(request)
            return
        }

        COWrapper.LOG_ERR("A sign-in provider lookup redirects to another site")
        replies[task.taskIdentifier] = nil
        completionHandler(nil)
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse,
                    completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
        if (response as? HTTPURLResponse)?.statusCode == 200 {
            completionHandler(.allow)
            return
        }

        // A redirect to another site was logged when it was refused.
        if replies[dataTask.taskIdentifier] != nil {
            COWrapper.LOG_DBG("A sign-in provider lookup was not answered with a 200")
        }

        replies[dataTask.taskIdentifier] = nil
        completionHandler(.cancel)
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive data: Data) {
        replies[dataTask.taskIdentifier]?.append(data)
        let count = replies[dataTask.taskIdentifier]?.count ?? 0
        if count > Self.maxReplyBytes {
            COWrapper.LOG_ERR("A sign-in provider lookup is at least \(count) bytes, over the limit of \(Self.maxReplyBytes) bytes")
            replies[dataTask.taskIdentifier] = nil
            dataTask.cancel()
        }
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        if isCancelled {
            return
        }

        // A reply dropped for a limit was logged when it was dropped.
        if error != nil && replies[task.taskIdentifier] != nil {
            COWrapper.LOG_DBG("A sign-in provider lookup failed or took too long")
            replies[task.taskIdentifier] = nil
        }

        finishedCount += 1
        if finishedCount < tasks.count {
            return
        }

        // The replies are read in the order they were asked for, so WebFinger wins.
        for task in tasks {
            guard let reply = replies[task.taskIdentifier], let text = String(data: reply, encoding: .utf8) else {
                continue
            }

            let provider = COWrapper.signInProviderOrigin(text)
            if !provider.isEmpty {
                COWrapper.LOG_DBG("The account named its sign-in provider")
                finish(provider)
                return
            }
        }

        finish(nil)
    }

    // The window closed, so its first page loads nowhere.
    func cancel() {
        isCancelled = true
        session?.invalidateAndCancel()
        session = nil
    }

    private func finish(_ provider: String?) {
        session?.finishTasksAndInvalidate()
        session = nil
        onDone(provider)
    }
}
