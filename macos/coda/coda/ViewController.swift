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

final class ConsoleController: NSWindowController {
    let webView: WKWebView

    init(webView: WKWebView) {
        self.webView = webView
        let style: NSWindow.StyleMask = [.titled, .closable, .resizable, .miniaturizable]
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1000, height: 640),
                              styleMask: style, backing: .buffered, defer: false)
        super.init(window: window)

        // put the webView into the window
        webView.translatesAutoresizingMaskIntoConstraints = false
        window.contentView?.addSubview(webView)

        if let content = window.contentView {
            NSLayoutConstraint.activate([
                webView.leadingAnchor.constraint(equalTo: content.leadingAnchor),
                webView.trailingAnchor.constraint(equalTo: content.trailingAnchor),
                webView.topAnchor.constraint(equalTo: content.topAnchor),
                webView.bottomAnchor.constraint(equalTo: content.bottomAnchor),
            ])
        }
    }

    required init?(coder: NSCoder) { fatalError("doesn't seem to matter") }
}

// A borderless window cannot normally become key, so it would not get the keys
// that drive the slideshow. Allow it to.
final class KeyableWindow: NSWindow {
    override var canBecomeKey: Bool { return true }
    override var canBecomeMain: Bool { return true }
}

final class PresentationController: NSWindowController {
    let webView: WKWebView

    init(webView: WKWebView) {
        self.webView = webView
        // Borderless and floating, filled to a screen by setting its frame.
        let window = KeyableWindow(contentRect: NSRect(x: 0, y: 0, width: 800, height: 600),
                                   styleMask: .borderless, backing: .buffered, defer: false)
        window.level = .floating
        window.isReleasedWhenClosed = false
        // Black, so any moment before the slide shows or during teardown is not
        // a flash of white.
        window.backgroundColor = .black
        super.init(window: window)

        // put the webView into the window
        webView.translatesAutoresizingMaskIntoConstraints = false
        window.contentView?.addSubview(webView)

        if let content = window.contentView {
            NSLayoutConstraint.activate([
                webView.leadingAnchor.constraint(equalTo: content.leadingAnchor),
                webView.trailingAnchor.constraint(equalTo: content.trailingAnchor),
                webView.topAnchor.constraint(equalTo: content.topAnchor),
                webView.bottomAnchor.constraint(equalTo: content.bottomAnchor),
            ])
        }
    }

    required init?(coder: NSCoder) { fatalError("doesn't seem to matter") }
}

// A WKWebView that accepts files dragged in from Finder and opens them as documents.
// Drags that originate inside the web content have a non-nildraggingSource, those are
// left to WKWebView's own HTML5 drag handling.
final class CODAWebView: WKWebView {
    override init(frame frameRect: CGRect, configuration: WKWebViewConfiguration) {
        super.init(frame: frameRect, configuration: configuration)
        registerForDraggedTypes([.fileURL])
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        registerForDraggedTypes([.fileURL])
    }

    private func droppedFileURLs(_ sender: NSDraggingInfo) -> [URL] {
        let options: [NSPasteboard.ReadingOptionKey: Any] = [.urlReadingFileURLsOnly: true]
        let urls =
            sender.draggingPasteboard.readObjects(
                forClasses: [NSURL.self],
                options: options) as? [URL]
        return urls ?? []
    }

    // Drags from within the page have a non-nil source and are handled by the base class.
    private func isExternalFileDrop(_ sender: NSDraggingInfo) -> Bool {
        return sender.draggingSource == nil && !droppedFileURLs(sender).isEmpty
    }

    private func setDropFeedbackVisible(_ visible: Bool) {
        // The toggles are registered by the page once its scripts have loaded,
        // so guard against an early drag before they exist.
        let method = visible ? "showDropOverlay" : "hideDropOverlay"
        let js = "window.app && window.app.\(method) && window.app.\(method)();"
        evaluateJavaScript(js) { (_, error) in
            if let error {
                NSLog("Error toggling drop overlay: %@", error.localizedDescription)
            }
        }
    }

    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        if isExternalFileDrop(sender) {
            setDropFeedbackVisible(true)
            return .copy
        }
        return super.draggingEntered(sender)
    }

    override func draggingUpdated(_ sender: NSDraggingInfo) -> NSDragOperation {
        if isExternalFileDrop(sender) {
            return .copy
        }
        return super.draggingUpdated(sender)
    }

    override func draggingExited(_ sender: NSDraggingInfo?) {
        setDropFeedbackVisible(false)
        super.draggingExited(sender)
    }

    override func prepareForDragOperation(_ sender: NSDraggingInfo) -> Bool {
        if isExternalFileDrop(sender) {
            return true
        }
        return super.prepareForDragOperation(sender)
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        guard isExternalFileDrop(sender) else {
            return super.performDragOperation(sender)
        }

        setDropFeedbackVisible(false)
        let urls = droppedFileURLs(sender)
        ViewController.openDocuments(urls)
        return !urls.isEmpty
    }

    // The page receives every modified key before the menus do, and it consumes Ctrl-Tab. While
    // the window has more than one tab, Ctrl-Tab and Shift-Ctrl-Tab select the next and the
    // previous tab here.
    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        let modifiers = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if event.type == .keyDown && event.keyCode == 48 /* kVK_Tab */
            && modifiers.subtracting(.shift) == .control,
           let window, (window.tabbedWindows?.count ?? 0) > 1 {
            if modifiers.contains(.shift) {
                window.selectPreviousTab(nil)
            } else {
                window.selectNextTab(nil)
            }
            return true
        }
        return super.performKeyEquivalent(with: event)
    }
}

class ViewController: NSViewController, WKScriptMessageHandlerWithReply, WKNavigationDelegate, WKUIDelegate {

    /// Access to the NSDocument (document loading & saving infrastructure).
    var document: Document!

    /// The actual webview holding the document.
    var webView: WKWebView!

    var consoleController: ConsoleController!

    var presentationController: PresentationController!

    /// Whether UI testing mode is active.
    private lazy var isUITesting: Bool = {
        ProcessInfo.processInfo.arguments.contains("--uitesting")
    }()

    /// Offscreen text view that accumulates all "lok" messages for XCUITest assertions.
    private var testMessageLog: NSTextView?

    /// Handle this document webview is registered under in WebDriverManager.
    private var webDriverHandle: String?

    /// True while this document's view has been dropped on purpose. The document stays
    /// loaded in the engine.
    private(set) var isViewDiscarded = false

    /// When the webview now in place was built.
    private var viewLiveSince = Date()

    /// The value of the live-view limit's counter when this document's window last became
    /// the main one. The higher the value, the more recently the user was on it.
    var lastActiveTick: UInt64 = 0

    /// True while a drop of this view waits for the save it asked for.
    var dropWaitsForSave = false

    /// True from the moment this view is asked to save for a drop until its window is main
    /// again, so one drop asks for one save.
    var dropSaveAsked = false

    var displayConnectionObserver: AnyObject!
    var screenCount: Int = 0

    override func viewDidLoad() {
        super.viewDidLoad()

        buildWebView()

        if isUITesting {
            let scrollView = NSScrollView(frame: NSRect(x: -10000, y: 0, width: 100, height: 100))
            let textView = NSTextView(frame: NSRect(x: 0, y: 0, width: 100, height: 100))
            textView.isEditable = false
            textView.setAccessibilityIdentifier("CODA.TestMessageLog")
            scrollView.documentView = textView
            self.view.addSubview(scrollView)
            testMessageLog = textView
        }
    }

    /**
     * Make the webview that holds the document, and put it in this controller's view.
     */
    private func buildWebView() {
        // Setup jsHandler as the entry point to call back from JavaScript
        let contentController = WKUserContentController()
        contentController.addScriptMessageHandler(self, contentWorld: .page, name: "lok")
        ViewController.addDiagnosticMessageHandlers(to: contentController, handler: self)

        let config = WKWebViewConfiguration()
        config.preferences.isElementFullscreenEnabled = true
        config.userContentController = contentController
        ViewController.allowLocalCrossFrameAccess(config)
        // Media embedded in the document, such as a video on a slide, reaches the page as
        // cool: URLs. WebKit copies this configuration, handler included, for the windows that
        // the page opens, such as the slideshow.
        config.setURLSchemeHandler(CoolURLSchemeHandler(viewController: self), forURLScheme: "cool")
        // The page is our own, so a slideshow video may start, with sound, as soon as its slide
        // appears, with no click first.
        config.mediaTypesRequiringUserActionForPlayback = []

        // Create the web view
        webView = CODAWebView(frame: .zero, configuration: config)
        webView.navigationDelegate = self
        webView.uiDelegate = self
        ViewController.applyUIZoom(to: webView)

#if DEBUG
        // Enable possibility to debug the webview from Safari
        webView.isInspectable = true
#endif

        // Add it to the view controller's view
        self.view.addSubview(webView)

        webView.setAccessibilityIdentifier("CODA.DocumentWebView")

        webView.translatesAutoresizingMaskIntoConstraints = false
        NSLayoutConstraint.activate([
            webView.leadingAnchor.constraint(equalTo: self.view.leadingAnchor),
            webView.trailingAnchor.constraint(equalTo: self.view.trailingAnchor),
            webView.topAnchor.constraint(equalTo: self.view.topAnchor),
            webView.bottomAnchor.constraint(equalTo: self.view.bottomAnchor)
        ])

        // Register this webview with the WebDriver manager (no-op when
        // the WebDriver server is not running).
        webDriverHandle = WebDriverManager.shared.register(webView: webView)

        viewLiveSince = Date()
    }

    deinit {
        if let h = webDriverHandle {
            WebDriverManager.shared.unregister(handle: h)
        }
    }

    /**
     * Load the the document; to be called from the Document (NSDocument) instance.
     */
    func loadDocument(_ document: Document) {
        self.document = document
        // The page in front of the user is a new one from here, whether this is the first
        // load, a reload after its renderer died, or a view built again after a discard.
        viewLiveSince = Date()
        self.document.loadDocumentInWebView(webView: webView, permission: "edit")
    }

    /**
     * Open each file URL as a document, NSDocumentController updates the recent
     * documents list and activates an already-open window instead of opening a duplicate.
     */
    static func openDocuments(_ urls: [URL]) {
        for url in urls {
            NSDocumentController.shared.openDocument(withContentsOf: url, display: true) { _, _, error in
                if let error {
                    NSLog("openDocument failed for %@: %@", url as NSURL, error as NSError)
                }
            }
        }
    }

    /**
     * Show an open panel for a file input element in our webView (the WKUIDelegate
     * callback). The panel offers every file type: the public WKOpenPanelParameters
     * does not carry the input element's accept attribute.
     */
    func webView(_ webView: WKWebView,
                 runOpenPanelWith parameters: WKOpenPanelParameters,
                 initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping ([URL]?) -> Void) {

        let panel = NSOpenPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = parameters.allowsDirectories
        panel.allowsMultipleSelection = parameters.allowsMultipleSelection

        panel.beginSheetModal(for: view.window!) { result in
            if result == .OK {
                completionHandler(panel.urls)
            }
            else {
                completionHandler(nil)
            }
        }
    }

    // WebKit calls this variant for each message in turn, so the messages are handled in the order
    // the page posted them:
    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage,
                               replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) {
        if let reply = handleScriptMessage(message, replyHandler: replyHandler) {
            replyHandler(reply.0, reply.1)
        }
    }

    // A nil result means that the reply comes later, through replyHandler:
    private func handleScriptMessage(_ message: WKScriptMessage,
                                     replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) -> (Any?, String?)? {
        if ViewController.handleDiagnosticMessage(message) {
            return (nil, nil)
        }

        switch message.name {

        case "lok":
            if let body = message.body as? String {
                COWrapper.LOG_DBG("To Online: '\(COWrapper.abbreviatedMessage(body))'")

                if isUITesting, let log = testMessageLog {
                    log.string += body + "\n"
                }

                if body == "BYE" {
                    COWrapper.LOG_TRC("Document window terminating on JavaScript side. Closing our end of the socket.")
                    view.window?.performClose(nil)
                    return (nil, nil)
                }

                if body == "EXCHANGEMONITORS" {
                    exchangeMonitors()
                    return (nil, nil)
                }

                if body.hasPrefix("GRANTLINKEDFILES ") {
                    grantLinkedFiles(String(body.dropFirst("GRANTLINKEDFILES ".count)))
                    return (nil, nil)
                }

                if ViewController.handleFetchAIModels(body, replyHandler: replyHandler) {
                    return nil
                }

                if let result = ViewController.handleDocumentMessage(body, document: document) {
                    return result
                }

                // The picked document opens in its own window; return the
                // originating window to its document view.
                let returnToDocumentView: () -> Void = { [weak self] in
                    self?.webView?.evaluateJavaScript("window.app?.map?.backstageView?.returnToDocumentView();")
                }

                if let result = ViewController.handleBackstageMessage(body, onOpened: returnToDocumentView) {
                    return result
                }

                // Just send the message
                COWrapper.handleMessage(with: document, message: body)
            }

        default:
            if let body = message.body as? String {
                COWrapper.LOG_ERR("Unrecognized kind of message received from WebView: \(message.name):\(body)")
            }
            else {
                COWrapper.LOG_ERR("Unrecognized kind of message received from WebView: \(message.name)")
            }
        }

        return (nil, nil)
    }

    static func handleDocumentMessage(_ body: String, document: Document) -> (Any?, String?)? {
        if let result = handleAppMessage(body) {
            return result
        }
        if body == "HULLO" {
            // A HULLO while the connection is up comes from a reload of the page.
            if document.closeNotificationSignalFd != -1 {
                COWrapper.detach(document)
                document.fakeClientFd = COWrapper.fakeSocketSocket()
                COWrapper.LOG_DBG("HULLO: rejoining appDocId \(document.appDocId) after a reload")
            }

            // Now we know that the JS has started completely
            COWrapper.handleHULLO(with: document)
            return (nil, nil)
        }
        else if body.hasPrefix("COMMANDSTATECHANGED ") {
            // State changes are already handled in the Document's
            // handleStateChanged(), straight from the engine's message stream,
            // so the page's echo of them carries nothing new. Swallowing it here
            // keeps it from being forwarded back to the engine as a client
            // message.
            return (nil, nil)
        }
        else if body.hasPrefix("COMMANDRESULT ") {
            // Command results are already handled in the Document's
            // handleUnoCommandResult(), straight from the engine's message
            // stream, so the page's echo of them carries nothing new.
            // Swallowing it here keeps it from being forwarded back to the
            // engine as a client message.
            return (nil, nil)
        }
        else if body == "READONLYNOTICEDISMISSED" {
            document.readOnlyNoticeDismissed = true
            return (nil, nil)
        }
        else if body == "EDITMODE on" || body == "EDITMODE off" {
            document.isInEditMode = body == "EDITMODE on"
            return (nil, nil)
        }
        else if body == "PRINT" {
            guard COWrapper.isKitDocumentLoaded(document) else {
                COWrapper.LOG_ERR("PRINT was ignored: the document is not loaded yet")
                return (nil, nil)
            }

            document.printDocument(nil)
            return (nil, nil)
        }
        else if body == "FOCUSIFHWKBD" {
            COWrapper.LOG_ERR("TODO: Implement FOCUSIFHWKBD")
            /*
            if isExternalKeyboardAttached() {
                let hwKeyboardMagic = """
                        {
                            if (window.MagicToGetHWKeyboardWorking) {
                                window.MagicToGetHWKeyboardWorking();
                            }
                        }
                        """
                self.webView.evaluateJavaScript(hwKeyboardMagic) { (result, error) in
                    if let error = error {
                        COOLWrapper.LOG_ERR("Error after \(hwKeyboardMagic): \(error.localizedDescription)")
                        if let jsException = (error as NSError).userInfo["WKJavaScriptExceptionMessage"] as? String {
                            COOLWrapper.LOG_ERR("JavaScript exception: \(jsException)")
                        }
                    }
                }
            }
            */
            return (nil, nil)
        }
        else if body == "FONTPICKER" {
            COWrapper.LOG_ERR("TODO: Implement FONTPICKER")
            /*
            // Font picker is not available on macOS like on iOS, but you can use NSFontPanel
            let fontManager = NSFontManager.shared
            fontManager.target = self
            fontManager.action = #selector(changeFont(_:))
            fontManager.orderFrontFontPanel(self)
            */
            return (nil, nil)
        }
        else if body == "SYNCSETTINGS" {
            // The editor frame of an account window gets no secrets (it is in the remote server's
            // origin):
            COWrapper.syncSettings(with: document, withSecrets: document.editorFrame == nil)
            return (nil, nil)
        }
        else if body == "OPENSECONDARYVIEW" {
            document.openSecondaryView()
            return (nil, nil)
        }
        else if body.hasPrefix("SETDARKMODE ") {
            COWrapper.setDarkMode(body == "SETDARKMODE true")
            return (nil, nil)
        }
        else if body.hasPrefix("TABTHUMBNAIL ") {
            document.setTabThumbnail(fromDataURL: String(body.dropFirst("TABTHUMBNAIL ".count)))
            return (nil, nil)
        }
        // Other Options dialog native backend, shared with the Backstage
        // web view (see handleSettingsMessage).
        else if let settingsResult = ViewController.handleSettingsMessage(body) {
            return settingsResult
        }
        else if body.hasPrefix("downloadas ") {
            let messageBodyItems = body.components(separatedBy: " ")
            var format: String?
            if messageBodyItems.count >= 2 {
                for item in messageBodyItems[1...] {
                    if item.hasPrefix("format=") {
                        format = String(item.dropFirst("format=".count))
                    }
                }
                guard let format = format else { return (nil, nil) }

                // Handle special "direct-" formats
                var adjustedFormat = format
                if adjustedFormat.hasPrefix("direct-") {
                    adjustedFormat = String(adjustedFormat.dropFirst("direct-".count))
                }

                // Save the document in the requested format
                let tmpFileDirectory = FileManager.default.temporaryDirectory.appendingPathComponent("export")
                do {
                    try FileManager.default.createDirectory(at: tmpFileDirectory, withIntermediateDirectories: true, attributes: nil)
                } catch {
                    COWrapper.LOG_ERR("Could not create directory \(tmpFileDirectory.path)")
                    return (nil, nil)
                }

                // Remove the original extension from the file name and add the adjustedFormat
                guard let tmpFileName = document.tempFileURL?.deletingPathExtension().appendingPathExtension(adjustedFormat).lastPathComponent else { return (nil, nil) }
                let downloadAsTmpURL = tmpFileDirectory.appendingPathComponent(tmpFileName)

                // Remove any existing file
                do {
                    try FileManager.default.removeItem(at: downloadAsTmpURL)
                } catch {
                    // File may not exist, ignore error
                }

                // Perform the actual Save As
                COWrapper.saveAs(with: document, url: downloadAsTmpURL.absoluteString, format: adjustedFormat, filterOptions: nil)

                // Verify the file was saved
                let fileExists = FileManager.default.fileExists(atPath: downloadAsTmpURL.path)
                if !fileExists {
                    COWrapper.LOG_ERR("Could not save to '\(downloadAsTmpURL.path)'")
                    return (nil, nil)
                }

                // Present a save panel to let the user choose where to save the file
                let savePanel = NSSavePanel()
                savePanel.directoryURL = FileManager.default.homeDirectoryForCurrentUser
                savePanel.nameFieldStringValue = tmpFileName
                savePanel.begin { (result) in
                    if result == .OK, let url = savePanel.url {
                        do {
                            try FileManager.default.copyItem(at: downloadAsTmpURL, to: url)
                            // Remove the temporary file
                            try FileManager.default.removeItem(at: downloadAsTmpURL)
                        } catch {
                            COWrapper.LOG_ERR("Error during file save: \(error)")
                        }
                    }
                }
            }
            return (nil, nil)
        }
        else if body == "uno .uno:SaveAs" {
            // Trigger the NSDocument Save As… panel
            document.saveAs(nil)
            return (nil, nil)
        }
        else if body.hasPrefix("exportfile ") {
            // The kit's COKitCallbackType::EXPORT_FILE branch sends this for
            // export flows like .uno:ExportToPDF (PDF with options).
            // The file has already been written to a tmp URL; show a
            // native NSSavePanel and copy it to the user's choice.
            var fileUrlString: String?
            for item in body.dropFirst("exportfile ".count).components(separatedBy: " ") {
                if item.hasPrefix("url=") {
                    fileUrlString = String(item.dropFirst("url=".count))
                }
            }
            guard let urlString = fileUrlString,
                  let srcURL = URL(string: urlString),
                  FileManager.default.fileExists(atPath: srcURL.path) else {
                COWrapper.LOG_ERR("exportfile: source file missing: \(fileUrlString ?? "(no url)")")
                return (nil, nil)
            }

            // Suggest the document's own name with the exported file's
            // extension, not the kit's temp-file name (which carries the
            // internal jail/sandbox filename). Mirrors the downloadas path.
            let suggestedName = document.tempFileURL?
                .deletingPathExtension()
                .appendingPathExtension(srcURL.pathExtension)
                .lastPathComponent ?? srcURL.lastPathComponent
            let savePanel = NSSavePanel()
            savePanel.directoryURL = FileManager.default.homeDirectoryForCurrentUser
            savePanel.nameFieldStringValue = suggestedName
            savePanel.begin { result in
                if result == .OK, let dstURL = savePanel.url {
                    do {
                        if FileManager.default.fileExists(atPath: dstURL.path) {
                            try FileManager.default.removeItem(at: dstURL)
                        }
                        try FileManager.default.copyItem(at: srcURL, to: dstURL)
                    } catch {
                        COWrapper.LOG_ERR("exportfile: copy failed: \(error)")
                    }
                }
                try? FileManager.default.removeItem(at: srcURL)
            }
            return (nil, nil)
        }
        else if body.hasPrefix("extensionsavefile ") {
            // A JS extension (see browser Control.Extension.ts) generated a
            // file - e.g. LibreLogo's PICTURE "x.svg" export - and asked to
            // save it to the filesystem. The bytes travel base64 in the
            // message; write them to a temp file and offer a save panel,
            // mirroring the exportfile flow.
            let defaultName = NSLocalizedString("file", comment: "Name offered in the save panel for a file an extension made, when it has no name")
            var name = defaultName
            var base64: String?
            for item in body.dropFirst("extensionsavefile ".count).components(separatedBy: " ") {
                if item.hasPrefix("name=") {
                    name = String(item.dropFirst("name=".count)).removingPercentEncoding ?? defaultName
                } else if item.hasPrefix("data=") {
                    base64 = String(item.dropFirst("data=".count))
                }
                // mime= is accepted but not needed for a filesystem save
            }
            guard let base64 = base64, let data = Data(base64Encoded: base64) else {
                COWrapper.LOG_ERR("extensionsavefile: missing or invalid data")
                return (nil, nil)
            }
            let sanitized = (name as NSString).lastPathComponent
            let savePanel = NSSavePanel()
            savePanel.directoryURL = FileManager.default.homeDirectoryForCurrentUser
            savePanel.nameFieldStringValue = sanitized.isEmpty ? defaultName : sanitized
            savePanel.begin { result in
                if result == .OK, let dstURL = savePanel.url {
                    do {
                        try data.write(to: dstURL)
                    } catch {
                        COWrapper.LOG_ERR("extensionsavefile: write failed: \(error)")
                    }
                }
            }
            return (nil, nil)
        }

        return nil
    }

    /**
     * Zooms the whole page by the user interface zoom from the Options dialog. With no zoom picked,
     * the page is at its normal size, which already follows the scaling of the display.
     */
    static func applyUIZoom(to webView: WKWebView) {
        let percent = COWrapper.uiZoomPercent()
        webView.pageZoom = percent > 0 ? min(max(CGFloat(percent) / 100, 0.25), 5.0) : 1.0
    }

    /**
     * Applies the user interface zoom to every web view in the view tree, except to those of the
     * slideshow and the presenter console.
     */
    private static func applyUIZoom(inside view: NSView?) {
        guard let view else {
            return
        }
        if let webView = view as? WKWebView,
           !(webView.window?.windowController is PresentationController),
           !(webView.window?.windowController is ConsoleController) {
            applyUIZoom(to: webView)
        }
        for subview in view.subviews {
            applyUIZoom(inside: subview)
        }
    }

    /**
     * The macOS JavaScript routes postMobileError and postMobileDebug to the "error" and "debug"
     * message handlers. Registers both on the given content controller.
     */
    static func addDiagnosticMessageHandlers(to contentController: WKUserContentController,
                                             handler: WKScriptMessageHandlerWithReply,
                                             world: WKContentWorld = .page) {
        contentController.addScriptMessageHandler(handler, contentWorld: world, name: "error")
        contentController.addScriptMessageHandler(handler, contentWorld: world, name: "debug")
#if DEBUG
        addConsoleForwarding(to: contentController, handler: handler, world: world)
#endif
    }

    /** Counterpart to addDiagnosticMessageHandlers, for use when tearing a web view down. */
    static func removeDiagnosticMessageHandlers(from contentController: WKUserContentController?,
                                                world: WKContentWorld = .page) {
        contentController?.removeScriptMessageHandler(forName: "error", contentWorld: world)
        contentController?.removeScriptMessageHandler(forName: "debug", contentWorld: world)
#if DEBUG
        contentController?.removeScriptMessageHandler(forName: "console", contentWorld: world)
#endif
    }

    private static func addConsoleForwarding(to contentController: WKUserContentController,
                                             handler: WKScriptMessageHandlerWithReply,
                                             world: WKContentWorld) {
        contentController.addScriptMessageHandler(handler, contentWorld: world, name: "console")
        let levels = COWrapper.traceEnabled()
            ? "['debug', 'log', 'info', 'warn', 'error']" : "['warn', 'error']"
        let source = consoleForwardingScript.replacingOccurrences(of: "%LEVELS%", with: levels)
        contentController.addUserScript(WKUserScript(source: source, injectionTime: .atDocumentStart,
                                                     forMainFrameOnly: false, in: world))
    }

    private static let consoleForwardingScript = #"""
        (function () {
            const port = window.webkit && window.webkit.messageHandlers
                && window.webkit.messageHandlers.console;
            if (!port) return;
            const shorten = function (url) {
                return String(url).replace(/^.*\/Contents\/Resources\//, '');
            };
            const describe = function (value) {
                if (typeof value === 'string') return value;
                if (value instanceof Error)
                    return value.stack ? value.message + '\n' + value.stack : String(value);
                try {
                    const json = JSON.stringify(value);
                    return json === undefined ? String(value) : json;
                } catch (e) {
                    return String(value);
                }
            };
            const send = function (level, text, where) {
                try {
                    const reply = port.postMessage({ level: level, message: text, location: where });
                    if (reply && reply.catch) reply.catch(function () {});
                } catch (e) {
                }
            };
            // In a WebKit stack, line 2 is the code that called the console method:
            const callerLocation = function () {
                const line = (new Error().stack || '').split('\n')[2] || '';
                return shorten(line.substring(line.indexOf('@') + 1));
            };
            for (const level of %LEVELS%) {
                const original = console[level];
                console[level] = function (...args) {
                    send(level, args.map(describe).join(' '), callerLocation());
                    return original.apply(console, args);
                };
            }
            window.addEventListener('error', function (event) {
                const where = event.filename
                    ? shorten(event.filename) + ':' + event.lineno + ':' + event.colno
                    : shorten(window.location.pathname);
                send('error', 'Uncaught ' + (event.error ? describe(event.error) : event.message),
                     where);
            });
            window.addEventListener('unhandledrejection', function (event) {
                send('error', 'Unhandled rejection: ' + describe(event.reason),
                     shorten(window.location.pathname));
            });
        })();
        """#

    private static func logConsoleMessage(_ message: WKScriptMessage) {
        guard let body = message.body as? [String: Any],
              let level = body["level"] as? String,
              let text = body["message"] as? String else { return }
        let location = body["location"] as? String ?? ""
        let line = "JS console [\(level)] \(location): \(text)"
        if level == "warn" || level == "error" {
            COWrapper.LOG_DBG(line)
        } else {
            COWrapper.LOG_TRC(line)
        }
    }

    /** Logs an "error" or "debug" message from a web view. Returns true if it was one of those. */
    static func handleDiagnosticMessage(_ message: WKScriptMessage) -> Bool {
        switch message.name {
        case "error":
            COWrapper.LOG_ERR("Error from WebView: \(message.body as? String ?? "")")
            return true
        case "debug":
            COWrapper.LOG_DBG("Debug from WebView: \(message.body as? String ?? "")")
            return true
        case "console":
            logConsoleMessage(message)
            return true
        default:
            return false
        }
    }

    /**
     * Functionality shared by the "normal" backstage (that opens when the user chooses "File" in the notebookbar) and the "startup" backstage (that has the templates etc.).
     *
     * @param body: The message (command) that we want to handle
     * @param onClose: In case this is called from backstage that is a separate window & should close the backstage itself, this is what will be called to do that.
     *
     * The return value is either nil (means the message was not handled), or pair that would be returned from the handler.
     */
    /**
     * The UI is loaded from file://, and WKWebView gives file:// frames unique
     * opaque "null" origins, so the Options dialog iframe is cross-origin to its
     * parent and the direct window.parent.postMobileCall() bridge is blocked
     * with a SecurityError (postMessage is exempt, which is why the handshake
     * works). Allow file:// documents to access other file:// documents, which
     * removes that barrier.
     *
     * This is the WKWebView equivalent of what the other apps do with the same
     * file:// UI: the Windows app passes Chromium's --allow-file-access-from-files
     * (CODA.cpp), and QtWebEngine enables LocalContentCanAccessFileUrls by
     * default. On all three the main UI is plain file://; the cool:// scheme only
     * serves embedded media. This is the narrow file->file relaxation, not the
     * broad file->any-origin allowUniversalAccessFromFileURLs. KVC-only setting,
     * applied to our own bundled content.
     */
    static func allowLocalCrossFrameAccess(_ configuration: WKWebViewConfiguration) {
        configuration.preferences.setValue(true, forKey: "allowFileAccessFromFileURLs")
    }

    /**
     * Native backend for the Options dialog (adminIntegratorSettings), shared by
     * the document web view and the Backstage web view. Bridges to the Desktop::
     * layer in common/SettingsStorage.cpp, mirroring the Windows (CODA.cpp) and
     * Qt (Bridge.cpp) apps. Returns nil if `body` is not a settings message.
     */
    static func handleSettingsMessage(_ body: String) -> (Any?, String?)? {
        if body == "FETCHSETTINGSCONFIG" {
            return (COWrapper.fetchSettingsConfig(), nil)
        }
        else if body.hasPrefix("FETCHSETTINGSFILE ") {
            let relPath = String(body.dropFirst("FETCHSETTINGSFILE ".count))
            // The JS caller reads `result.content`, so reply with an object.
            return (["content": COWrapper.fetchSettingsFile(relPath)], nil)
        }
        else if body.hasPrefix("UPLOADSETTINGS ") {
            COWrapper.uploadSettings(String(body.dropFirst("UPLOADSETTINGS ".count)))
            return (nil, nil)
        }
        else if body.hasPrefix("DELETESETTINGS ") {
            COWrapper.deleteSettings(String(body.dropFirst("DELETESETTINGS ".count)))
            return (nil, nil)
        }
        else if body == "GETUIZOOM" {
            return (Int(COWrapper.uiZoomPercent()), nil)
        }
        else if body.hasPrefix("SETUIZOOM ") {
            guard let percent = Int32(body.dropFirst("SETUIZOOM ".count)) else {
                COWrapper.LOG_ERR("Invalid user interface zoom: \(body)")
                return (nil, nil)
            }
            COWrapper.setUIZoomPercent(percent)
            // The zoom is a preference of the whole app, so every open window follows it at once.
            for window in NSApp.windows {
                applyUIZoom(inside: window.contentView)
            }
            return (nil, nil)
        }
        // FETCHAIMODELS is handled separately (asynchronously) by the message
        // handlers, since it performs a network request; see handleFetchAIModels().
        return nil
    }

    // The model list comes from a network request, so the reply follows once the request is done:
    static func handleFetchAIModels(_ body: String, replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) -> Bool {
        guard body.hasPrefix("FETCHAIMODELS ") else {
            return false
        }

        let payload = String(body.dropFirst("FETCHAIMODELS ".count))
        Task {
            replyHandler(await fetchAIModels(payload), nil)
        }
        return true
    }

    // The engine answers once it has initialised, and under its own lock, so the reply follows once
    // a thread of its own has the answer:
    static func handleGlobalCommandValues(_ body: String, replyHandler: @escaping @MainActor @Sendable (Any?, String?) -> Void) -> Bool {
        guard body.hasPrefix("GETGLOBALCOMMANDVALUES ") else {
            return false
        }

        let command = String(body.dropFirst("GETGLOBALCOMMANDVALUES ".count))
        DispatchQueue.global(qos: .userInitiated).async {
            let values = COWrapper.globalCommandValues(command)
            Task { @MainActor in
                replyHandler(values, nil)
            }
        }
        return true
    }

    /**
     * Fetch an AI provider's model list for the Options dialog. The desktop apps
     * have no server-side proxy, so the app issues the request itself, mirroring
     * Qt's Desktop::fetchAIModels(). The payload is {"provider","apiKey","baseUrl"};
     * returns the provider's JSON body verbatim ({"data":[...]} or its own error
     * JSON), or an {"error":...} JSON of our own.
     */
    static func fetchAIModels(_ payload: String) async -> String {
        guard let data = payload.data(using: .utf8),
              let obj = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else {
            return #"{"error":"Invalid payload"}"#
        }

        let provider = (obj["provider"] as? String) ?? ""
        let apiKey = (obj["apiKey"] as? String) ?? ""
        var baseUrl = (obj["baseUrl"] as? String) ?? ""

        if provider.isEmpty || apiKey.isEmpty {
            return #"{"error":"Missing provider or apiKey"}"#
        }

        if provider != "custom" {
            // Keep in sync with preCannedAIProviderBaseUrl() in wsd/FileServer.cpp
            // and the same map in qt/Application.cpp.
            let preCanned = [
                "openai": "https://api.openai.com",
                "groq": "https://api.groq.com/openai",
                "together": "https://api.together.xyz",
                "mistral": "https://api.mistral.ai",
            ]
            guard let mapped = preCanned[provider] else {
                return #"{"error":"Unknown provider"}"#
            }
            baseUrl = mapped
        } else if baseUrl.isEmpty {
            return #"{"error":"Missing baseUrl for custom provider"}"#
        }

        if baseUrl.hasSuffix("/") {
            baseUrl.removeLast()
        }
        guard let url = URL(string: baseUrl + "/v1/models") else {
            return #"{"error":"Invalid baseUrl"}"#
        }

        var request = URLRequest(url: url)
        request.setValue("Bearer \(apiKey)", forHTTPHeaderField: "Authorization")
        request.setValue("application/json", forHTTPHeaderField: "Content-Type")

        do {
            let (body, _) = try await URLSession.shared.data(for: request)
            return String(data: body, encoding: .utf8)
                ?? #"{"error":"Non-text response from the AI provider"}"#
        } catch {
            return #"{"error":"Failed to reach the AI provider"}"#
        }
    }

    /**
     * Messages that the app answers the same way with or without a document. Returns nil for any
     * other message.
     */
    static func handleAppMessage(_ body: String) -> (Any?, String?)? {
        if body.hasPrefix("HYPERLINK ") {
            var reveal: ObjCBool = false
            if let target = COWrapper.linkTarget(String(body.dropFirst("HYPERLINK ".count)), reveal: &reveal) {
                if reveal.boolValue {
                    NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: target)])
                } else if target.hasPrefix("/") {
                    NSWorkspace.shared.open(URL(fileURLWithPath: target))
                } else if let url = URL(string: target) {
                    NSWorkspace.shared.open(url)
                }
            }
            return (nil, nil)
        }
        else if body == "ABOUT" {
            (NSApp.delegate as? AppDelegate)?.showAboutPanel(nil)
            return (nil, nil)
        }
        else if body == "LICENSE" {
            guard let url = Bundle.main.url(forResource: "LICENSE", withExtension: "html") else {
                COWrapper.LOG_ERR("LICENSE.html not found in bundle")
                return (nil, nil)
            }

            NSWorkspace.shared.open(url)
            return (nil, nil)
        }
        else if body.hasPrefix("TEXTCLIPBOARD ") {
            let text = String(body.dropFirst("TEXTCLIPBOARD ".count))
            NSPasteboard.general.clearContents()
            NSPasteboard.general.setString(text, forType: .string)
            return (nil, nil)
        }

        return nil
    }

    // The value of the message's "account=" item.
    private static func accountIdOf(_ body: String) -> String? {
        let item = body.components(separatedBy: " ").last { $0.hasPrefix("account=") }
        return item.map { String($0.dropFirst("account=".count)) }
    }

    static func handleBackstageMessage(_ body: String, onClose: (() -> Void)? = nil, onOpened: (() -> Void)? = nil) -> (Any?, String?)? {
        if let result = handleAppMessage(body) {
            return result
        }
        if let settingsResult = handleSettingsMessage(body) {
            return settingsResult
        }
        if body == "GETRECENTDOCS" {
            return (RecentFiles.serialize(), nil)
        }
        else if body == "GETVERSIONINFO" {
            return (COWrapper.versionInfo(), nil)
        }
        else if body.hasPrefix("newdoc ") {
            let messageBodyItems = body.components(separatedBy: " ")
            var type: String?
            var templatePath: String?
            if messageBodyItems.count >= 2 {
                for item in messageBodyItems[1...] {
                    if item.hasPrefix("type=") {
                        type = String(item.dropFirst("type=".count))
                    } else if item.hasPrefix("template=") {
                        templatePath = String(item.dropFirst("template=".count)).removingPercentEncoding
                    }
                }

                let kind: DocumentController.NewKind
                switch type {
                    case "calc": kind = .spreadsheet
                    case "impress": kind = .presentation
                    case "draw": kind = .drawing
                    default : kind = .text
                }

                (NSDocumentController.shared as? DocumentController)?.createDocument(fromTemplateFor: kind, templatePath: templatePath)
            }

            onClose?()
            return (nil, nil)
        }
        else if body.hasPrefix("opendoc ") {
            let messageBodyItems = body.components(separatedBy: " ")
            var fileURLString: String?
            if messageBodyItems.count >= 2 {
                for item in messageBodyItems[1...] {
                    if item.hasPrefix("file=") {
                        fileURLString = String(item.dropFirst("file=".count)).removingPercentEncoding
                    }
                }
            }

            guard let fileURLString, let url = URL(string: fileURLString) else {
                return (nil, "Invalid opendoc message (missing/invalid file=...)")
            }

            // Open via NSDocument / NSDocumentController
            ViewController.openDocuments([url])

            onClose?()
            return (nil, nil)
        }
        else if body.hasPrefix("openremote ") {
            // The message is "openremote <server> account=<id>".
            let messageBodyItems = body.components(separatedBy: " ")
            let address = messageBodyItems[1]
            guard let accountId = accountIdOf(body), let url = URL(string: address) else {
                COWrapper.LOG_DBG("openremote: the message has no account id or no valid address")
                return (nil, nil)
            }

            CloudAccountWindow.open(accountId: accountId, url: url)
            return (nil, nil)
        }
        else if body.hasPrefix("removecloudaccount ") {
            // The message is "removecloudaccount account=<id>".
            if CloudAccountWindow.hasDocument(accountId: accountIdOf(body) ?? "") {
                COWrapper.LOG_DBG("removecloudaccount: refused, the account still has open documents")
                return ("refused", nil)
            }

            return (nil, nil)
        }
        else if body == "uno .uno:Open" {
            // FIXME A real message would be preferred over intercepting a uno command; but this is what the backstage currently uses
            (NSDocumentController.shared as? DocumentController)?.focusOrPresentOpenPanel(onPick: onOpened)

            onClose?()
            return (nil, nil)
        }
        else if body == "uno .uno:Quit" {
            // Terminating asks AppKit to review every open document first, so a document that has
            // changed is saved before the application goes away.
            NSApp.terminate(nil)
            return (nil, nil)
        }

        return nil // not handled
    }

    /// The document links to files, the chapters of a master document for example, in a folder
    /// the sandbox does not let the app read. Once the user chose that folder, the engine reads
    /// them where they are, and their links are updated, which choosing the folder agrees to.
    func grantLinkedFiles(_ json: String) {
        guard let data = json.data(using: .utf8),
              let object = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let links = object["links"] as? [[String: Any]] else {
            COWrapper.LOG_ERR("GRANTLINKEDFILES without a list of links")
            return
        }
        let files = links.compactMap { ($0["url"] as? String).flatMap { URL(string: $0) } }
            .filter { $0.isFileURL }
        guard !files.isEmpty else { return }

        LinkedFolderAccess.ask(for: files, window: view.window) { [weak self] granted in
            guard granted, let self, let document = self.document else { return }
            COWrapper.handleMessage(with: document, message: "allowlinkupdate")
        }
    }

    func exchangeMonitors() {
        let screens = NSScreen.screens
        if (screens.count < 2) {
            return
        }

        let presWindow = self.presentationController != nil ? self.presentationController.window : nil
        let consoleWindow = self.consoleController != nil ? self.consoleController.window : nil

        var origConsoleScreen = 0
        var origPresentationScreen = 0
        for i in 0...screens.count-1 {
            if (consoleWindow != nil && NSContainsRect(screens[i].frame, consoleWindow!.frame)) {
                origConsoleScreen = i
            }
            if (presWindow != nil && NSContainsRect(screens[i].frame, presWindow!.frame)) {
                origPresentationScreen = i
            }
        }

        let newConsoleScreen = (origConsoleScreen + 1) % screens.count
        var newPresentationScreen = origPresentationScreen

        if (consoleWindow != nil) {
            // Rotate the console screen and rotate the presentation screen
            // every time the console catches up to it for the case there
            // are more than two screens. Typically there's just two screens
            // and they just swap.
            if (newConsoleScreen == newPresentationScreen) {
                newPresentationScreen = (newPresentationScreen + 1) % screens.count
            }
        } else {
            newPresentationScreen = (newPresentationScreen + 1) % screens.count
        }

        if (presWindow != nil) {
            placeWindow(presWindow!, onScreen: screens[newPresentationScreen])
            presWindow!.makeFirstResponder(self.presentationController.webView)
        }
        if (consoleWindow != nil) {
            placeWindow(consoleWindow!, onScreen: screens[newConsoleScreen])
        }
    }

    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration, for navigationAction: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {

        // The fragment values are set where window.open is called, in
        // browser/src/slideshow/SlideShowPresenter.ts and PresenterConsole.js.
        // The # arrives percent encoded (about:blank%23coda-...), so the
        // fragment accessor is nil; match the token in the whole URL string
        // instead. Only the slideshow and presenter console are claimed here;
        // any other window.open is left to the default behaviour.
        let urlString = navigationAction.request.url?.absoluteString ?? ""
        let isConsole = urlString.contains("coda-console")
        let isPresentation = urlString.contains("coda-presentation")
        if (!isConsole && !isPresentation) {
            return nil
        }

        let childWebView = WKWebView(frame: .zero, configuration: configuration)
        childWebView.uiDelegate = self

#if DEBUG
        // Enable possibility to debug the slideshow and presenter console windows from Safari
        childWebView.isInspectable = true
#endif

        installDisplayConnectionMonitor()

        NSApp.presentationOptions = [.autoHideMenuBar, .autoHideDock]

        // Place only the new window. Re-framing the live slideshow window can
        // disturb its rendering.
        if (isConsole) {
            self.consoleController = ConsoleController(webView: childWebView)
            placeConsoleWindow()
            kickPresentationWindow()
        } else {
            self.presentationController = PresentationController(webView: childWebView)
            placePresentationWindow()
        }

        return childWebView
    }

    // Opening the console window can drop the slideshow window's first presented
    // frame. A static slide renders only once, so force the window to lay out and
    // present again. A frame that really changes is needed; the same frame can be
    // optimised away.
    func kickPresentationWindow() {
        if (self.presentationController == nil) {
            return
        }
        DispatchQueue.main.async {
            guard let presWindow = self.presentationController?.window else { return }
            let (laptopScreen, externalScreen) = self.pickScreens()
            let target = (externalScreen ?? laptopScreen).frame
            var nudge = target
            nudge.origin.y += 1
            presWindow.setFrame(nudge, display: false, animate: false)
            presWindow.setFrame(target, display: true, animate: false)
            presWindow.makeFirstResponder(self.presentationController?.webView)
        }
    }

    // The console stays on the document window's screen; the slideshow goes on
    // any other screen. Keying off the document window's screen is stable: it
    // does not shift when a window becomes key, unlike a main-screen test.
    func pickScreens() -> (NSScreen, NSScreen?) {
        let documentScreen = self.view.window?.screen ?? NSScreen.main ?? NSScreen.screens.first!
        var externalScreen: NSScreen? = nil
        for screen in NSScreen.screens {
            if (screen != documentScreen) {
                externalScreen = screen
                break
            }
        }
        return (documentScreen, externalScreen)
    }

    func placeWindow(_ window: NSWindow, onScreen screen: NSScreen) {
        window.setFrame(screen.frame, display: true, animate: false)
        window.setIsVisible(true)
        window.makeKeyAndOrderFront(nil)
    }

    func placePresentationWindow() {
        guard let presWindow = presentationController?.window else { return }
        let (laptopScreen, externalScreen) = pickScreens()
        let presenterScreen = externalScreen ?? laptopScreen
        placeWindow(presWindow, onScreen: presenterScreen)
        presWindow.makeFirstResponder(presentationController.webView)
    }

    func placeConsoleWindow() {
        guard let consoleWindow = consoleController?.window else { return }
        let (laptopScreen, externalScreen) = pickScreens()
        if (externalScreen != nil) {
            // Fill the screen but stay a titled window, because borderless stops
            // its web view rendering. Hide the title bar and buttons and extend
            // the content over them so it still looks full screen.
            consoleWindow.styleMask.insert(.fullSizeContentView)
            consoleWindow.titlebarAppearsTransparent = true
            consoleWindow.titleVisibility = .hidden
            consoleWindow.titlebarSeparatorStyle = .none
            consoleWindow.standardWindowButton(.closeButton)?.isHidden = true
            consoleWindow.standardWindowButton(.miniaturizeButton)?.isHidden = true
            consoleWindow.standardWindowButton(.zoomButton)?.isHidden = true
            placeWindow(consoleWindow, onScreen: laptopScreen)
        } else {
            // One screen: the console floats on top of the full screen
            // presentation. Give it most of the work area, but leave a margin
            // so the presentation stays visible around the edges and the user
            // can see it is running underneath.
            // The presentation window is at the floating level, so the console
            // has to be at least that level too, otherwise it would be drawn
            // behind the presentation no matter the front-to-back order.
            consoleWindow.level = .floating
            let area = laptopScreen.visibleFrame
            let size = NSSize(width: area.width * 17 / 20, height: area.height * 17 / 20)
            let origin = NSPoint(x: area.minX + (area.width - size.width) / 2,
                                 y: area.minY + (area.height - size.height) / 2)
            consoleWindow.setFrame(NSRect(origin: origin, size: size), display: true, animate: false)
            consoleWindow.makeKeyAndOrderFront(nil)
        }
    }

    // Re-place both windows, for when the screen layout changes.
    func arrangePresentationWindows() {
        placePresentationWindow()
        placeConsoleWindow()
    }

    func installDisplayConnectionMonitor() {
        if (self.displayConnectionObserver != nil) {
            return
        }
        self.screenCount = NSScreen.screens.count
        let center = NotificationCenter.default
        self.displayConnectionObserver = center.addObserver(
            forName: NSApplication.didChangeScreenParametersNotification,
            object: nil,
            queue: OperationQueue.main) { _ in
                if (self.screenCount != NSScreen.screens.count) {
                    self.screenCount = NSScreen.screens.count
                    self.arrangePresentationWindows()
                }
        }
    }

    func endPresentation() {
        if (self.displayConnectionObserver != nil) {
            NotificationCenter.default.removeObserver(self.displayConnectionObserver!)
            self.displayConnectionObserver = nil
        }

        if (self.presentationController != nil) {
            self.presentationController.window?.orderOut(nil)
            self.presentationController.close()
            self.presentationController = nil
        }
        if (self.consoleController != nil) {
            self.consoleController.window?.orderOut(nil)
            self.consoleController.close()
            self.consoleController = nil
        }

        // Bring back the menu bar and Dock.
        NSApp.presentationOptions = []
    }

    /**
     * Destroy this document's webview, and with it the web content process that renders it.
     * The document stays loaded in the engine with any unsaved change.
     */
    func discardView() {
        if isViewDiscarded || webView == nil {
            return
        }

        NSLog("CollaboraOffice: discarding the view of appDocId %d", document?.appDocId ?? -1)

        // The presentation and console windows are extra views onto this document and they
        // are driven by the webview that is about to go.
        endPresentation()

        // Release the connection first, which marks the document as one that is kept loaded
        // with no view of its own.
        document?.detachFromView()

        if let handle = webDriverHandle {
            WebDriverManager.shared.unregister(handle: handle)
            webDriverHandle = nil
        }

        // The message handler holds this controller, and the page it belongs to is going.
        webView.configuration.userContentController.removeAllScriptMessageHandlers()
        webView.navigationDelegate = nil
        webView.uiDelegate = nil
        webView.removeFromSuperview()
        webView = nil

        isViewDiscarded = true
    }

    /**
     * Build a webview again and rejoin the document left loaded under this document's
     * appDocId.
     */
    func restoreView() {
        guard isViewDiscarded, let document = self.document else {
            return
        }

        NSLog("CollaboraOffice: restoring the view of appDocId %d", document.appDocId)

        isViewDiscarded = false
        buildWebView()
        loadDocument(document)
    }

    /// True when this view is one that may be dropped at all: it shows a document with a
    /// file of its own, and nothing else is drawing from it.
    var mayDiscardView: Bool {
        guard let document = self.document, !isViewDiscarded, webView != nil else {
            return false
        }
        // A document with no file would need a Save As dialog to get one.
        if document.fileURL == nil {
            return false
        }
        return presentationController == nil && consoleController == nil
    }

    /// True while any part of this document's window is on screen. A background tab, a
    /// minimised window and a window on another Space are all off screen by this measure.
    var isWindowVisible: Bool {
        guard let window = view.window else {
            return false
        }
        return window.occlusionState.contains(.visible)
    }

    /// True when this view can be dropped right now, which asks only whether the document
    /// holds a change that is not on disk yet.
    var isReadyToDiscardView: Bool {
        guard let document = self.document else {
            return false
        }
        return !document.isModified && !document.isSaveInFlight
    }

    /// Milliseconds this view still has to stay live before it may be dropped, or 0 when it
    /// has had its time. A view keeps its place for a few seconds after it is built, which
    /// is long enough to load its page and rejoin its document.
    var msUntilViewSettled: Int {
        let settleSeconds = 5.0
        let remaining = settleSeconds - Date().timeIntervalSince(viewLiveSince)
        return remaining <= 0 ? 0 : Int(remaining * 1000)
    }

    /// The web content process that rendered this webview died. The webview is now blank
    /// and the JavaScript that drove it is gone.
    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        let isMain = webView == self.webView
        let isPresentation = self.presentationController != nil && webView == self.presentationController.webView
        let isConsole = self.consoleController != nil && webView == self.consoleController.webView
        let which = isMain ? "main" : (isPresentation ? "presentation" : (isConsole ? "console" : "other"))
        NSLog("CollaboraOffice: the %@ renderer died for appDocId %d, client fd %d", which, self.document?.appDocId ?? -1, self.document?.fakeClientFd ?? -1)

        // The presentation and console windows are extra views onto this same document,
        // and only the main webview holds the connection to the in-process server.
        if isMain, let document = self.document {
            document.detachFromView()

            // Load the page again into the same webview, which gives it a fresh renderer.
            // The document keeps its appDocId, so the new connection rejoins the document
            // still loaded in the engine, with any unsaved changes.
            loadDocument(document)
        }
    }

    func webViewDidClose(_ webView: WKWebView) {
        // Closing either window ends the show and tears down the other too.
        let isPresentation = self.presentationController != nil && webView == self.presentationController.webView
        let isConsole = self.consoleController != nil && webView == self.consoleController.webView
        if (isPresentation || isConsole) {
            endPresentation()
        }
    }
}
