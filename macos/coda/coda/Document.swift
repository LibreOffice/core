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
#if canImport(CryptoKit)
import CryptoKit
#endif
import PDFKit
import WebKit

/**
 * Represents a document in the application.
 */
class Document: NSDocument {

    // MARK: - Properties

    /// For the COWrapper to send the messages to the right file descriptor.
    @objc
    var fakeClientFd: Int32 = -1

    /// A connected fake-socket pair belonging to this document: closing the signal
    /// end makes the watched end readable, which marks the end of this document's
    /// engine connection. Both stay -1 until the connection is established.
    @objc
    var closeNotificationSignalFd: Int32 = -1
    @objc
    var closeNotificationWatchedFd: Int32 = -1

    /// ID to identify the document to be able to get access to lok::Document (eg. for printing)
    @objc
    var appDocId: Int32 = -1

    /// The webview that contains the document.
    var webView: WKWebView!

    /// The iframe the page is in, or nil when the page is the main frame of webView.
    var editorFrame: WKFrameInfo?

    // The page of a remote document saves and uploads it, so AppKit must not
    // ask about its changes. The account window asks the page when it closes.
    // The changes of a secondary view are the first view's to save.
    override var isDocumentEdited: Bool {
        return editorFrame == nil && !isSecondaryView && super.isDocumentEdited
    }

    /// This is one more view of a document that another Document has open, from the debug
    /// tools. It shares the appDocId and the temporary file of the first.
    @objc
    var isSecondaryView = false

    /// The user dismissed the notice that the file cannot be written, on a page of this view.
    var readOnlyNoticeDismissed = false

    /// The page of this view is in edit mode.
    var isInEditMode = false {
        didSet {
            if isInEditMode != oldValue {
                invalidateRestorableState()
            }
        }
    }

    /// The window of this view was restored from a session in which the page was in edit mode,
    /// and the page has not loaded since.
    private var restoredInEditMode = false

    /// The key of isInEditMode in the restorable state of the window.
    private static let editModeRestorationKey = "CODAEditMode"

    /// The secondary views of this document that are open.
    private var secondaryViews: [Document] = []

    /// The number in the window title of the next secondary view. The first view is view 1.
    private var nextViewNumber = 2

    /// The number in the window title of this secondary view.
    private var viewNumber = 0

    /// The document that this secondary view shows.
    private weak var firstView: Document?

    /// True from the moment the connection to the in-process server is released until a
    /// new one is established. The document stays loaded in the engine throughout.
    var isDetached = false

    /// An image of what the document shows, in a 240 x 135 frame, for the card on its tab. Nil
    /// until the page has sent one.
    private(set) var tabThumbnail: NSImage?

    /// The URL of the temporary directory where the document's working files are stored.
    private var tempDirectoryURL: URL?

    /// The URL of the temporary file that represents the "live" version of the document.
    @objc
    var tempFileURL: URL?

    /// This is the welcome slideshow (that needs a special parameter when opening)
    var isWelcome = false

    /// This is a newly created document (from a template).
    var isNewDocument = false

    /// The document type (UTI) for this document, set explicitly for new documents
    var documentType: String?

    /** Parameters for a deferred Save / Save As… request. */
    private struct PendingSave {
        let url: URL
        let typeName: String
        let operation: NSDocument.SaveOperationType
        let completion: (((any Error)?) -> Void)
        /** Change-count token captured when the save started; used to clear only if nothing new happened. */
        let token: Any
    }

    /** Stashed Save / Save As… request while edits are still dirty (nil when none). */
    private var pendingSave: PendingSave?

    /// Make sure the isModified access can be atomic.
    private var modifiedLock = NSLock()
    private var _isModified: Bool = false

    /// Observe the fileURL changes, so that we can remember the window size per document.
    private var fileURLObservation: NSKeyValueObservation?

    /**
     * Modified status mirrored from the core.
     */
    var isModified: Bool {
        get {
            modifiedLock.lock()
            let value = _isModified
            modifiedLock.unlock()

            return value
        }
        set {
            // schedule UI updates after we release the lock
            var changeUpdate: (() -> Void)?

            modifiedLock.lock()

            let oldValue = _isModified
            _isModified = newValue

            // non-modified -> modified: Mark that the document became edited
            if !oldValue && newValue {
                updateChangeCount(.changeDone)
            }
            // modified -> non-modified: Clear the mark unless there is an ongoing saving operation
            else if oldValue && !newValue && pendingSave == nil {
                changeUpdate = {
                    self.updateChangeCount(.changeCleared)
                    // The content is on disk, so this document's view can be dropped now
                    // rather than waiting for the next window to become main.
                    LiveViewLimit.shared.schedule()
                }
            }

            modifiedLock.unlock()

            // change the "Edited" mark
            if let changeUpdate {
                DispatchQueue.main.async(execute: changeUpdate)
            }
        }
    }

    /// True while a save this document asked the engine for has not come back yet.
    var isSaveInFlight: Bool {
        modifiedLock.lock()
        defer { modifiedLock.unlock() }
        return pendingSave != nil
    }

    /**
     * Atomically checks dirty state and, if dirty, stashes a pending save target. Returns true if pending was set.
     */
    private func setPendingIfModified(url: URL,
                                      typeName: String,
                                      saveOperation: NSDocument.SaveOperationType,
                                      force: Bool = false,
                                      completionHandler: @escaping ((any Error)?) -> Void) -> Bool {
        modifiedLock.lock()
        defer { modifiedLock.unlock() }
        if _isModified || force {
            let t = self.changeCountToken(for: saveOperation)
            pendingSave = PendingSave(url: url, typeName: typeName, operation: saveOperation, completion: completionHandler, token: t)
            return true
        }

        return false
    }

    /** What the engine reported about a .uno:Save. */
    enum SaveOutcome {
        /// The engine wrote the document to tempFileURL. wasModified tells whether it
        /// had edits to write, which only a save that was asked to write regardless
        /// reports as false.
        case saved(wasModified: Bool)
        /// The engine had nothing to write, so tempFileURL already holds the current
        /// content. This is how it answers a save of an unmodified document that was
        /// asked to skip writing in that case.
        case nothingToSave
        /// The engine could not write the document.
        case failed
    }

    /**
     * Called with the result of a .uno:Save command from the engine; completes any pending
     * Save / Save As…
     *
     * A pending request is completed by writing tempFileURL out, both when the engine
     * wrote it and when it reported nothing to write - in the latter case the file is
     * current from an earlier write, so its content is the one to save. Only a real
     * failure fails the request, so the caller (and with it, for example, a quit
     * waiting on the save) always gets an answer rather than waiting forever.
     */
    func triggerSave(_ outcome: SaveOutcome) {
        // Grab and clear the pending request atomically.
        var ps: PendingSave?

        modifiedLock.lock()
        ps = pendingSave
        pendingSave = nil
        modifiedLock.unlock()

        COWrapper.LOG_DBG("Save result from the engine: \(outcome), pending request: \(ps != nil)")

        if let ps {
            switch outcome {
            case .saved, .nothingToSave:
                // Finish the original AppKit request: write the bytes and call its original completion
                DispatchQueue.main.async {
                    self.performPendingSave(ps)
                }
            case .failed:
                DispatchQueue.main.async {
                    ps.completion(CocoaError(.fileWriteUnknown))
                }
            }
        }
        else if case .saved(let wasModified) = outcome, wasModified, editorFrame == nil {
            // No pending AppKit request → internal/webview save: ask AppKit to Save (or show Save As… if untitled)
            DispatchQueue.main.async {
                self.performImplicitSave()
            }
        }
    }

    // MARK: - deinit

    deinit {
        fileURLObservation?.invalidate()
    }


    // MARK: - NSDocument Overrides

    /**
     * Enables autosaving.
     */
    override class var autosavesInPlace: Bool {
        return true
    }

    /**
     * Creates the window controllers for the document.
     *
     * Default to a nicer size when opening the document the 1st time, or update
     * the window size according to what we remember (per document).
     */
    override func makeWindowControllers() {
        // Load the storyboard and get the window controller.
        let storyboard = NSStoryboard(name: "Main", bundle: nil)
        let identifier = NSStoryboard.SceneIdentifier("DocumentWindowController")
        guard let windowController = storyboard.instantiateController(withIdentifier: identifier) as? WindowController else {
            fatalError("Unable to find DocumentWindowController in storyboard.")
        }

        // Assign a per-document autosave name early
        let initialName = FrameAutosaveHelper.keyName(for: self)
        windowController.windowFrameAutosaveName = initialName
        windowController.shouldCascadeWindows = false

        addWindowController(windowController)

        if let viewController = windowController.contentViewController as? ViewController {
            viewController.loadDocument(self)
        }

        // One more document view holds a renderer, so the limit has something new to weigh.
        LiveViewLimit.shared.noteDocumentOpened()

        // Ensure the window exists so we can apply a default if no saved frame yet
        windowController.loadWindow()
        if let win = windowController.window {
            if isWelcome {
                // Border-less Welcome screen; we can't do it truly border-less (using .borderless),
                // because then it doesn't auto-close when the slideshow finishes.
                win.styleMask = [.titled, .resizable, .closable, .miniaturizable, .fullSizeContentView]
                win.titleVisibility = .hidden
                win.titlebarAppearsTransparent = true
                win.isMovableByWindowBackground = true

                // Hide traffic lights
                win.standardWindowButton(.closeButton)?.isHidden = true
                win.standardWindowButton(.miniaturizeButton)?.isHidden = true
                win.standardWindowButton(.zoomButton)?.isHidden = true
            }
            else {
                // Prefer tabbed approach for documents
                win.tabbingMode = .preferred
                win.tabbingIdentifier = "CollaboraDocumentTab"

                windowController.addNewDocumentToolbar()
            }

            // Set minimum window size
            win.minSize = NSSize(width: 800, height: 480)

            if isWelcome {
                // The size of the welcome window in CODA-Q and CODA-W: 16:9 and 40% of the width of
                // the screen, but at least 800x450 and at most 1280x720.
                win.minSize = NSSize(width: 800, height: 450)
                win.maxSize = NSSize(width: 1280, height: 720)
                FrameAutosaveHelper.applyDefaultFrame(win, widthFraction: 0.4, heightFraction: 0.4, ratio: 16.0/9.0)
            }
            else if !win.setFrameUsingName(initialName) {
                FrameAutosaveHelper.applyDefaultFrame(win, widthFraction: 0.95, heightFraction: 0.95)
            }

            // Set window icon based on document type
            let type = self.documentType ?? self.fileType ?? "org.oasis-open.opendocument.text"

            // For new/untitled documents, we need to set a represented URL to make the icon button appear
            if self.fileURL == nil && win.representedURL == nil {
                // Create a temporary represented URL so the icon button appears
                // Use the temp file URL if available, otherwise create a dummy one
                if let tempURL = self.tempFileURL {
                    win.representedURL = tempURL
                } else {
                    // Create a dummy URL with the appropriate extension
                    let ext: String
                    switch type {
                    case let t where t.contains("spreadsheet"):
                        ext = "ods"
                    case let t where t.contains("presentation"):
                        ext = "odp"
                    case let t where t.contains("text"):
                        ext = "odt"
                    default:
                        ext = "odt"
                    }
                    let dummyURL = URL(fileURLWithPath: "/tmp/Untitled.\(ext)")
                    win.representedURL = dummyURL
                }
            }

            // Set branded icon based on document type
            if let icon = Document.iconForType(typeName: type) {
                // General icon for the entire window
                win.standardWindowButton(.documentIconButton)?.image = icon

                // Show the icon at the right side of the tab in the tabbed view too
                let view = TabAccessoryView(image: icon)
                view.document = self
                NSLayoutConstraint.activate([
                    view.widthAnchor.constraint(equalToConstant: 24), // add some breathing space to the left and right, it's centered inside that
                    view.heightAnchor.constraint(equalToConstant: 16),
                ])
                win.tab.accessoryView = view
            }

            // A new document joins the tabs of the document window that the user was on last,
            // also when another window, such as the backstage, is in front at this moment.
            if !isWelcome, let tabbedWith = WindowController.lastMainDocumentWindow,
               tabbedWith !== win, tabbedWith.isVisible {
                tabbedWith.addTabbedWindow(win, ordered: .above)
            }
        }

        // Observe fileURL so we can switch/migrate the autosave key after first save/rename.
        fileURLObservation = observe(\.fileURL, options: [.new]) { [weak windowController] doc, _ in
            guard let wc = windowController else { return }
            let oldName = wc.windowFrameAutosaveName
            let newName = FrameAutosaveHelper.keyName(for: doc)
            if newName == oldName { return }

            FrameAutosaveHelper.migrateSavedFrame(from: oldName, to: newName)
            wc.windowFrameAutosaveName = newName

            // If there’s already a window, try to apply the stored frame for the new key.
            if let win = wc.window { _ = win.setFrameUsingName(newName) }
        }
    }

    /**
     * Called by the system when it wants to save or autosave the document.
     */
    override func data(ofType typeName: String) throws -> Data {
        guard let tempFileURL = self.tempFileURL else {
            // FIXME: handle error?
            return Data()
        }

        // Read the latest data from the temp file
        let data = try Data(contentsOf: tempFileURL)
        return data
    }

    /**
     * We save asynchronously, so that COOL can first write the file, and we can then copy it to the right location.
     */
    override func canAsynchronouslyWrite(to url: URL, ofType typeName: String, for saveOperation: NSDocument.SaveOperationType) -> Bool {
        return true
    }

    /**
     * Make sure that we first save by COOL when the user chooses to Save, and only then copy the content to the resulting place.
     */
    override func save(to url: URL, ofType typeName: String, for saveOperation: NSDocument.SaveOperationType, completionHandler: @escaping ((any Error)?) -> Void) {
        // A Save As of a remote document only writes a copy (the window still shows the remote
        // document, which later saves upload):
        let saveOperation = editorFrame != nil && saveOperation == .saveAsOperation
            ? .saveToOperation
            : saveOperation

        // The engine writes the relative links of the document, the chapters of a master
        // document for example, for the file it saves. Saved as another file, it is told that
        // file first, and saved into another folder it writes even an unmodified document, as
        // its links are written anew for that folder.
        let changesFile = saveOperation == .saveAsOperation || (saveOperation == .saveOperation && self.fileURL == nil)
        let changesFolder = changesFile && url.deletingLastPathComponent() != self.fileURL?.deletingLastPathComponent()
        if changesFile && url != self.fileURL {
            let allowed = CharacterSet.alphanumerics.union(CharacterSet(charactersIn: "-._~:/"))
            let encoded = url.absoluteString.addingPercentEncoding(withAllowedCharacters: allowed) ?? url.absoluteString
            COWrapper.handleMessage(with: self, message: "originaldocumenturl url=" + encoded)
        }

        if setPendingIfModified(url: url, typeName: typeName, saveOperation: saveOperation, force: changesFolder, completionHandler: completionHandler) {
            // we have to wait for COOL to save first
            DispatchQueue.main.async {
                COWrapper.handleMessage(with: self, message: changesFolder ? "save dontTerminateEdit=1" : "save dontTerminateEdit=1 dontSaveIfUnmodified=1")
            }
        }
        else {
            // all is good, we can proceed with copying the data from COOL
            super.save(to: url, ofType: typeName, for: saveOperation, completionHandler: completionHandler)
        }
    }

    /**
     * Calls super.save(...) to complete a pending Save / Save As…
     */
    private func performPendingSave(_ ps: PendingSave) {
        do {
            // Perform the actual write using NSDocument’s writing pipeline (uses data(ofType:)).
            try self.write(to: ps.url, ofType: ps.typeName, for: ps.operation, originalContentsURL: self.fileURL)

            // For Save As / first Save, adopt the new URL/type. Save To must NOT change fileURL.
            if ps.operation == .saveAsOperation || (ps.operation == .saveOperation && self.fileURL == nil) {
                self.fileURL = ps.url
                self.fileType = ps.typeName
            }

            // An autosave of a document that has no file yet goes to the autosave location, and
            // the document reopens from there when its window is restored.
            if ps.operation == .autosaveElsewhereOperation {
                self.autosavedContentsFileURL = ps.url
            }

            // fileModificationDate is NSDocument's record of the file's date on disk; a save
            // that leaves it older than the file makes the next save report the file as
            // changed by another application. The low-level write above does not maintain it
            // (the higher-level NSDocument saving pipeline normally does), so refresh it here.
            // Save To and autosave-elsewhere write somewhere other than the document's file
            // and keep the record unchanged, hence the URL comparison.
            if self.fileURL == ps.url,
               let attributes = try? FileManager.default.attributesOfItem(atPath: ps.url.path),
               let modificationDate = attributes[.modificationDate] as? Date {
                self.fileModificationDate = modificationDate
            }

            // Clear edited state only if nothing new happened since this save began.
            self.updateChangeCount(withToken: ps.token, for: ps.operation)

            // Tell AppKit the *original* save request completed (this unblocks the close button flow).
            DispatchQueue.main.async { ps.completion(nil) }
        }
        catch {
            COWrapper.LOG_ERR("Writing \(ps.url.path) failed: \(error.localizedDescription)")
            DispatchQueue.main.async { ps.completion(error) }
        }
    }

    /**
     * Performs an AppKit-driven save (or Save As… if the document is untitled) after a COOL-initiated flush.
     */
    private func performImplicitSave() {
        // This will show the Save panel if fileURL == nil, otherwise it saves in place.
        self.save(self)
    }

    /**
     * Restrict Save/Save As… formats to the document's current type, we currently can't change the type (yet).
     */
    override func writableTypes(for saveOperation: NSDocument.SaveOperationType) -> [String] {
        // Ask super for the default list (from Info.plist)
        let all = super.writableTypes(for: saveOperation)

        // Determine our current type name (best effort)
        guard let current = currentTypeNameForSavePanel() else {
            return all  // fallback: keep default list if we can't determine
        }

        // If super’s list includes it, return only that; otherwise still force just current.
        return all.contains(current) ? [current] : [current]
    }

    /**
     * Best-effort detection of this document’s current type name.
     */
    private func currentTypeNameForSavePanel() -> String? {
        // If the doc already knows its type, use it.
        if let t = self.fileType { return t }

        // If we were opened from a URL, ask the controller to infer it from contents.
        if let url = self.fileURL {
            return try? NSDocumentController.shared.typeForContents(of: url)
        }

        // Or try the tempFile
        if let url = self.tempFileURL {
            return try? NSDocumentController.shared.typeForContents(of: url)
        }

        // Fall back to the controller’s defaultType (may be nil).
        return NSDocumentController.shared.defaultType
    }

    /**
     * Called by the system when the document is opened. The system provides the file contents as `Data`.
     */
    override func read(from data: Data, ofType typeName: String) throws {
        // If fileURL is available (document opened from a file), preserve the
        // original filename. A new document has no name yet, so give it a plain
        // "Untitled" that reads well wherever the name is shown. The temporary
        // directory is already unique, so the file name does not need to carry a
        // unique suffix.
        let fileName: String
        if let fileURL = self.fileURL {
            fileName = fileURL.lastPathComponent
        }
        else {
            fileName = NSLocalizedString("Untitled", comment: "File name of a document that has not been saved yet; it has to be valid as a file name")
        }

        try writeTemporaryCopy(data, named: fileName)
    }

    /**
     * We create a non-predictable temporary directory using a UUID, and store the `data` there.
     */
    func writeTemporaryCopy(_ data: Data, named fileName: String) throws {
        // Create a unique temp directory
        let tempDirBase = FileManager.default.temporaryDirectory
        let uniqueDirName = UUID().uuidString
        let tempDir = tempDirBase.appendingPathComponent(uniqueDirName, isDirectory: true)

        try FileManager.default.createDirectory(at: tempDir, withIntermediateDirectories: true, attributes: nil)

        self.tempDirectoryURL = tempDir

        let tempFile = tempDir.appendingPathComponent(fileName)
        try data.write(to: tempFile, options: .atomic)

        self.tempFileURL = tempFile
    }

    /**
     * Implement printing.
     */
    override func printOperation(withSettings printSettings: [NSPrintInfo.AttributeKey : Any]) throws -> NSPrintOperation {
        // export to a temporary PDF file
        let tmpURL = FileManager.default
            .temporaryDirectory
            .appendingPathComponent(UUID().uuidString)
            .appendingPathExtension("pdf")

        // Leave form fields, comments and the password out of the printout,
        // like the browser does when printing to PDF.
        COWrapper.saveAs(with: self, url: tmpURL.absoluteString, format: "pdf",
                         filterOptions: "{\"ExportFormFields\":{\"type\":\"boolean\",\"value\":\"false\"},"
                             + "\"ExportNotes\":{\"type\":\"boolean\",\"value\":\"false\"},"
                             + "\"EncryptFile\":{\"type\":\"boolean\",\"value\":\"false\"}}")

        // load the PDF into a PDFView
        guard let pdfDocument = PDFDocument(url: tmpURL) else {
            throw CocoaError(.fileReadCorruptFile, userInfo: [NSURLErrorKey: tmpURL])
        }

        // we no longer need the file
        try? FileManager.default.removeItem(at: tmpURL)

        // The print dialog previews the pages on paper of the orientation the print info
        // carries, so a landscape document, such as a presentation, gets landscape paper.
        // The preview then shows the slides the way they are, and the automatic rotation
        // below only turns the pages that have the other orientation.
        if let firstPage = pdfDocument.page(at: 0) {
            self.printInfo.orientation = Document.paperOrientation(for: firstPage)
        }

        guard let op = pdfDocument.printOperation(for: self.printInfo, scalingMode: .pageScaleNone, autoRotate: true) else {
            throw CocoaError(.fileReadCorruptFile, userInfo: [NSURLErrorKey: tmpURL])
        }

        return op
    }

    /**
     * The orientation of the paper that the page fits without turning it: landscape when
     * the page is wider than it is tall as the viewer shows it, portrait otherwise.
     */
    private static func paperOrientation(for page: PDFPage) -> NSPrintInfo.PaperOrientation {
        let bounds = page.bounds(for: .mediaBox)

        // A page rotation of 90 or 270 degrees swaps the sides the viewer shows.
        let isTurned = (page.rotation / 90) % 2 != 0
        let shownWidth = isTurned ? bounds.height : bounds.width
        let shownHeight = isTurned ? bounds.width : bounds.height

        return shownWidth > shownHeight ? .landscape : .portrait
    }

    /*
     * Guard against double call of close().
     */
    private var isClosing = false

    override func encodeRestorableState(with coder: NSCoder) {
        super.encodeRestorableState(with: coder)
        coder.encode(isInEditMode, forKey: Document.editModeRestorationKey)
    }

    /**
     * The window controllers are made here, and the page starts loading with them, so the mode
     * of the page is read from the state before that.
     */
    override func restoreWindow(withIdentifier identifier: NSUserInterfaceItemIdentifier,
                                state: NSCoder,
                                completionHandler: @escaping (NSWindow?, (any Error)?) -> Void) {
        restoredInEditMode = state.decodeBool(forKey: Document.editModeRestorationKey)
        super.restoreWindow(withIdentifier: identifier, state: state,
                            completionHandler: completionHandler)
    }

    /**
     * Clean up the temporary directory when the document closes.
     */
    override func close() {
        // there is no guarrantee that close() is called just once, see
        // https://stackoverflow.com/questions/5627267/nsdocument-subclass-close-method-called-twice
        if isClosing { return }
        isClosing = true

        NSLog("CollaboraOffice: Closing document")

        // The secondary views go with the first, which owns the document.
        let views = secondaryViews
        secondaryViews = []
        for view in views {
            view.firstView = nil
            view.close()
        }

        firstView?.secondaryViews.removeAll { $0 === self }

        // The webview goes with the document, so stop offering it to the
        // WebDriver clients now. Waiting for it to be deallocated would keep it
        // on offer for as long as anything still holds the document.
        // (A remote document's webview stays with its account window.)
        if let webView, editorFrame == nil {
            WebDriverManager.shared.unregister(webView: webView)
        }

        COWrapper.bye(self)
        super.close()
        removeTemporaryDirectory()
    }

    /// Removes the directory of the working files of the document.
    func removeTemporaryDirectory() {
        if let tempDir = self.tempDirectoryURL {
            try? FileManager.default.removeItem(at: tempDir)
        }
    }

    /**
     * Common items like "lang" or "darkTheme" and alike, that are useful for the Backstage invocation too.
     */
    static func addCommonCOOLQueryItems(to components: inout URLComponents) {
        let lang = Locale.preferredLanguages.first ?? "en-US"
        components.queryItems?.append(URLQueryItem(name: "lang", value: lang))
        components.queryItems?.append(URLQueryItem(name: "dir", value: COWrapper.isRtlLanguage(lang) ? "rtl" : ""))

        // Dark mode: the saved choice wins, otherwise follow the system appearance.
        let systemDark = NSApp.effectiveAppearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
        let dark = COWrapper.darkMode(systemDefault: systemDark)
        components.queryItems?.append(URLQueryItem(name: "darkTheme", value: dark ? "true" : "false"))
    }

    /**
     * Release the connection to the in-process server after the view that used it died.
     * The appDocId and the temporary file stay, so the document is still there under them.
     */
    func detachFromView() {
        if isDetached {
            return
        }
        isDetached = true

        webView = nil
        COWrapper.detach(self)
    }

    /**
     * Open one more view of this document in a window of its own, as one more user would have it.
     * For the debug tools.
     */
    func openSecondaryView() {
        // A remote document is driven by the page's own collab connection, which another page
        // would not share.
        guard !isSecondaryView, !isWelcome, editorFrame == nil, appDocId != -1, tempFileURL != nil else {
            COWrapper.LOG_ERR("No secondary view for appDocId \(appDocId)")
            return
        }

        // The same file and appDocId reach the document broker that is already open. It adds a
        // session for this view, as for one more user.
        let second = Document()
        second.isSecondaryView = true
        second.firstView = self
        second.viewNumber = nextViewNumber
        nextViewNumber += 1
        second.appDocId = appDocId
        second.tempFileURL = tempFileURL
        second.documentType = documentType

        // Each new window steps down from the one opened last.
        let previousWindow = secondaryViews.last?.webView?.window ?? webView?.window
        secondaryViews.append(second)

        let storyboard = NSStoryboard(name: "Main", bundle: nil)
        let identifier = NSStoryboard.SceneIdentifier("DocumentWindowController")
        guard let windowController = storyboard.instantiateController(withIdentifier: identifier) as? WindowController else {
            fatalError("Unable to find DocumentWindowController in storyboard.")
        }
        windowController.shouldCascadeWindows = true
        second.addWindowController(windowController)

        if let win = windowController.window {
            // A secondary view is a window of its own, not a tab of the first.
            win.tabbingMode = .disallowed
            win.minSize = NSSize(width: 800, height: 480)
            if let previousWindow {
                win.setFrame(previousWindow.frame, display: false)
                win.setFrameTopLeftPoint(win.cascadeTopLeft(from: NSPoint(x: previousWindow.frame.minX,
                                                                          y: previousWindow.frame.maxY)))
            }
        }

        if let viewController = windowController.contentViewController as? ViewController {
            viewController.loadDocument(second)
        }
        windowController.showWindow(nil)
    }

    // The window title tells the views apart.
    override var displayName: String! {
        get {
            if isSecondaryView, let firstView {
                return String(format: NSLocalizedString("%1$@ (view %2$d)", comment: "Window title of a further view of an open document; %1$@ is the document's name, %2$d the number of the view"), firstView.displayName ?? "", viewNumber)
            }
            return super.displayName
        }
        set {
            super.displayName = newValue
        }
    }

    // A save goes to the first view, which has the file.
    override func save(_ sender: Any?) {
        if isSecondaryView {
            firstView?.save(sender)
            return
        }
        // A remote document has no file here, and its page uploads what the engine saves (as with
        // the page's own Save):
        if editorFrame != nil {
            COWrapper.handleMessage(with: self, message: "save dontTerminateEdit=1")
            return
        }
        super.save(sender)
    }

    func connect(webView: WKWebView) {
        self.webView = webView

        // The appDocId names the document to the in-process server for as long as the
        // document is open. A second call re-establishes the connection to the document
        // already loaded under this appDocId, so only the socket is fresh.
        if self.appDocId == -1 {
            self.appDocId = COWrapper.generateNewAppDocId()
        }
        self.fakeClientFd = COWrapper.fakeSocketSocket()
        self.isDetached = false

        NSLog("CollaboraOffice: load into webview with appDocId %d, client fd %d, temp file %@", self.appDocId, self.fakeClientFd, self.tempFileURL?.absoluteString ?? "<none>")
    }

    /**
     * Initiate loading of cool.html, which also triggers loading of the document via lokit.
     */
    func loadDocumentInWebView(webView: WKWebView, permission: String, isWelcome: Bool) {
        connect(webView: webView)

        guard let url = Bundle.main.url(forResource: "cool", withExtension: "html") else {
            fatalError("Resource 'cool.html' not found in the main bundle.")
        }

        var components = URLComponents(url: url, resolvingAgainstBaseURL: false)!

        components.queryItems = [
            URLQueryItem(name: "file_path", value: tempFileURL!.absoluteString),
            URLQueryItem(name: "permission", value: permission),
            URLQueryItem(name: "appdocid", value: "\(self.appDocId)"),
            URLQueryItem(name: "userinterfacemode", value: "notebookbar"),
        ]

        // Add lang and (potentially) darkTheme
        Document.addCommonCOOLQueryItems(to: &components)

        if !isNewDocument && !restoredInEditMode {
            components.queryItems?.append(URLQueryItem(name: "startreadonly", value: "true"))
        }
        restoredInEditMode = false

        if isWelcome {
            components.queryItems?.append(URLQueryItem(name: "welcome", value: "true"))
        }

        if isSecondaryView {
            components.queryItems?.append(URLQueryItem(name: "secondaryview", value: "true"))
        }

        if readOnlyNoticeDismissed {
            components.queryItems?.append(URLQueryItem(name: "readonlynoticedismissed", value: "true"))
        }

        let finalURL = components.url!
        let urlDir = url.deletingLastPathComponent()

        guard finalURL.isFileURL else {
            NSLog("cool.html not found in bundle")
            webView.loadHTMLString("<p>Couldn't access <code>cool.html</code>, this build is seriously broken.</p>", baseURL: nil)
            return
        }

        webView.loadFileURL(finalURL, allowingReadAccessTo: urlDir)
    }

    /**
     * Abbreviated message for debugging.
     */
    private func abbreviatedMessage(buffer: UnsafePointer<CChar>, length: Int) -> String {
        // Implement your logic or return a placeholder:
        let msgData = Data(bytes: buffer, count: length)
        let msgStr = String(data: msgData, encoding: .utf8) ?? "<non-UTF8 message>"
        return msgStr.prefix(100) + (msgStr.count > 100 ? "..." : "")
    }

    /// The prefixes of the engine messages the save handling reads for itself.
    private static let stateChangedPrefix = "statechanged: "
    private static let unoCommandResultPrefix = "unocommandresult:"

    /// Whether the message in the buffer starts with the given prefix.
    private func message(_ buffer: UnsafePointer<CChar>, length: Int,
                         hasPrefix prefix: String) -> Bool {
        let prefixLength = prefix.utf8.count
        return length > prefixLength && strncmp(buffer, prefix, prefixLength) == 0
    }

    /// The message in the buffer as a string.
    private func message(_ buffer: UnsafePointer<CChar>, length: Int) -> String {
        return String(
            decoding: UnsafeRawBufferPointer(start: UnsafeRawPointer(buffer), count: length),
            as: UTF8.self)
    }

    /**
     * Reads a statechanged message's payload, that is, the message with its prefix
     * dropped. The engine sends the state as "<command>=<value>", and as a JSON
     * object carrying the same members for the commands whose state does not fit
     * that form.
     *
     * The page reads the same payload in _onStateChangedMsg(), and this follows it:
     * the whitespace trimming only decides whether to read the payload as JSON and
     * is not carried into the state, and a payload that looks like JSON but does not
     * decode still gets split on the "=".
     */
    private func stateChange(fromPayload payload: String) -> CommandStateChange? {
        let trimmed = payload.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.hasPrefix("{"), trimmed.hasSuffix("}"),
           let change = try? JSONDecoder().decode(CommandStateChange.self,
                                                  from: Data(trimmed.utf8)) {
            return change
        }
        guard let equals = payload.firstIndex(of: "=") else {
            return nil
        }
        return CommandStateChange(commandName: String(payload[payload.startIndex..<equals]),
                                  state: String(payload[payload.index(after: equals)...]))
    }

    /**
     * Handles a statechanged message from the engine, which is where the app takes the
     * document's modified state and the command states from.
     *
     * Reading them here rather than from the page's account of them keeps the modified
     * state in step with the save results, which are read here as well: a save started
     * from the page then finds the state already settled, and does not ask the engine to
     * write a second time. The command states no longer wait for the page either, which
     * matters for a window that is not in front, whose page may be given little time to
     * run.
     *
     * They are applied on the main thread, being the document's edited mark and the
     * state of menu items.
     */
    private func handleStateChanged(buffer: UnsafePointer<CChar>, length: Int) {
        let payload = String(message(buffer, length: length)
            .dropFirst(Document.stateChangedPrefix.count))
        guard let change = stateChange(fromPayload: payload) else {
            return
        }

        DispatchQueue.main.async {
            if change.commandName == ".uno:ModifiedStatus" {
                self.isModified = change.state == "true"
            }
            (self.windowControllers.first as? WindowController)?
                .handleCommandStateChange(change)
        }
    }

    /**
     * Handles a unocommandresult message from the engine. The page receives the
     * message too, but its processing runs on the page's timers and animation
     * frames, which an occluded window's page may not run at all; a command result
     * that something waits on - like a save during quitting - completes here even
     * then. Only the .uno:Save result is handled so far.
     */
    private func handleUnoCommandResult(buffer: UnsafePointer<CChar>, length: Int) {
        let text = message(buffer, length: length)
        guard let brace = text.firstIndex(of: "{"),
              let result = try? JSONDecoder().decode(
                  CommandResult.self, from: Data(text[brace...].utf8)) else {
            return
        }

        if result.commandName == ".uno:Save" {
            if result.success == true {
                triggerSave(.saved(wasModified: result.wasModified == true))
            }
            else if result.result?.value == "unmodified" {
                triggerSave(.nothingToSave)
            }
            else {
                triggerSave(.failed)
            }
        }
    }

    @objc
    func send2JS(_ buffer: UnsafePointer<CChar>, length: Int) {
        let abbrMsg = abbreviatedMessage(buffer: buffer, length: length)
        COWrapper.LOG_TRC("To JS: \(abbrMsg)")

        let binaryMessage = COWrapper.isBinaryMessage(buffer, length: length)

        // Read what the save handling needs straight from the engine's message
        // stream, ahead of the page hand-off below. The messages are handled in the
        // order the engine sent them, which is what lets the state a save result is
        // judged against be the state that came with it.
        if !binaryMessage {
            if message(buffer, length: length, hasPrefix: Document.unoCommandResultPrefix) {
                handleUnoCommandResult(buffer: buffer, length: length)
            }
            else if message(buffer, length: length, hasPrefix: Document.stateChangedPrefix) {
                handleStateChanged(buffer: buffer, length: length)
            }
        }

        let pretext = binaryMessage
            ? "window.TheFakeWebSocket.onmessage({'data': window.atob('"
            : "window.TheFakeWebSocket.onmessage({'data': window.b64d('"
        let posttext = "')});"

        // Convert the buffer to Data
        let payloadData = Data(bytes: buffer, count: length)
        let encodedPayload = payloadData.base64EncodedString(options: [])

        // Construct the full JavaScript string
        let js = pretext + encodedPayload + posttext

        // Truncate for logging
        let truncatedJS = js.count > 100 ? (js.prefix(100) + "...") : js[...]
        COWrapper.LOG_TRC("Evaluating JavaScript: \(truncatedJS)")

        // Evaluate on main queue
        DispatchQueue.main.async {
            self.evaluateInClient(js, logText: String(truncatedJS))
        }
    }

    /// Run JavaScript in the client of this document, on the main thread. logText stands for the
    /// script in the log.
    func evaluateInClient(_ js: String, logText: String) {
        // A document whose view was dropped, or whose renderer died, has no page to hand this to.
        guard let webView = self.webView else {
            COWrapper.LOG_TRC("No view for appDocId \(self.appDocId), dropping: \(logText)")
            return
        }
        // For a remote document, CODA runs in the "coda" world, so its scripts go there too.
        let world = self.editorFrame == nil ? WKContentWorld.page : CloudAccountWindow.world
        webView.evaluateJavaScript(js, in: self.editorFrame, in: world) { result in
            if case .failure(let error as NSError) = result {
                COWrapper.LOG_ERR("Error after \(logText): \(error.localizedDescription)")
                if let jsException = error.userInfo["WKJavaScriptExceptionMessage"] as? String {
                    COWrapper.LOG_ERR("JavaScript exception: \(jsException)")
                }
            }
        }
    }

    /// Keep the image in a PNG data URL as the tab thumbnail. Any other string is ignored.
    func setTabThumbnail(fromDataURL dataURL: String) {
        let prefix = "data:image/png;base64,"
        guard dataURL.hasPrefix(prefix),
              let data = Data(base64Encoded: String(dataURL.dropFirst(prefix.count))),
              let image = NSImage(data: data) else { return }
        tabThumbnail = image
        // The card on the tab shows the name above the image, so the tab needs no tooltip of
        // its own.
        windowControllers.first?.window?.tab.toolTip = ""
    }

    /// Returns the correct icon for a document type
    static func iconForType(typeName: String) -> NSImage? {
        // Use branded icons from Assets catalog
        let iconName: String?
        switch typeName {
        case "org.oasis-open.opendocument.text",
             "org.openoffice.text",
             "com.microsoft.word.doc",
             "org.openxmlformats.wordprocessingml.document",
             "org.openxmlformats.wordprocessingml.document.macroEnabled",
             "org.openxmlformats.wordprocessingml.template",
             "org.openxmlformats.wordprocessingml.template.macroEnabled",
             "public.rtf":
            iconName = "DocumentIcon"
        case "org.oasis-open.opendocument.spreadsheet",
             "org.openoffice.spreadsheet",
             "com.microsoft.excel.xls",
             "org.openxmlformats.spreadsheetml.sheet",
             "org.openxmlformats.spreadsheetml.sheet.macroEnabled",
             "com.microsoft.excel.sheet.binary.macroEnabled",
             "org.openxmlformats.spreadsheetml.template",
             "org.openxmlformats.spreadsheetml.template.macroEnabled":
            iconName = "SpreadsheetIcon"
        case "org.oasis-open.opendocument.presentation",
             "org.openoffice.presentation",
             "com.microsoft.powerpoint.ppt",
             "org.openxmlformats.presentationml.presentation",
             "org.openxmlformats.presentationml.presentation.macroEnabled",
             "org.openxmlformats.presentationml.template",
             "org.openxmlformats.presentationml.template.macroEnabled":
            iconName = "PresentationIcon"
        case "org.oasis-open.opendocument.graphics",
             "org.openoffice.graphics",
             "org.libreoffice.visio-document":
            iconName = "DrawingIcon"
        default:
            iconName = nil
        }

        // Load from Assets catalog
        if let name = iconName, let image = NSImage(named: name) {
            return image
        }

        // Fallback to app icon
        return NSApp.applicationIconImage
    }
}

/**
 * Helper class containing functions for handling autosaving the size of the window.
 */
private class FrameAutosaveHelper {


    /**
     * Helper function for handling Window's maxSize.
     */
    @inline(__always) private static func effMax(_ v: CGFloat) -> CGFloat { v > 0 ? v : .greatestFiniteMagnitude }

    /**
     * Resize window to fractions of visible width & height, and center it on the target screen.
     */
    static func applyDefaultFrame(_ window: NSWindow, widthFraction: CGFloat, heightFraction: CGFloat, ratio: CGFloat? = nil) {
        // Choose the screen the window will appear on (fallback to main/first if unknown).
        let screen = window.screen ?? NSScreen.main ?? NSScreen.screens.first!
        let vf = screen.visibleFrame

        // Fraction for width and height (ideal target before constraints)
        let targetW = floor(vf.width * widthFraction)
        let targetH = floor(vf.height * heightFraction)

        let minSize = window.minSize
        let maxSize = window.maxSize

        let clampedW: CGFloat
        let clampedH: CGFloat
        if let r = ratio, r > 0 {
            // Maintain aspect ratio r = width/height, drive by width primarily.
            // Derive allowed width interval from BOTH width and height constraints.
            let minAllowedW = max(minSize.width, r * minSize.height)
            let maxAllowedW = min(effMax(maxSize.width), effMax(maxSize.height) * r)

            // Start from target width; clamp into feasible interval.
            var w = max(minAllowedW, min(maxAllowedW, targetW))
            var h = w / r

            // Defensive: after rounding, enforce height limits by nudging width accordingly (keep ratio).
            if h < minSize.height {
                h = minSize.height
                w = r * h
            }
            else if maxSize.height > 0 && h > maxSize.height {
                h = maxSize.height
                w = r * h
            }

            clampedW = w
            clampedH = h
        }
        else {
            // No ratio requested -> independent clamping
            clampedW = max(minSize.width, min(effMax(maxSize.width), targetW))
            clampedH = max(minSize.height, min(effMax(maxSize.height), targetH))
        }

        // Position so that the window is centered
        let x = vf.origin.x + (vf.width - clampedW) / 2.0
        let y = vf.origin.y + (vf.height - clampedH) / 2.0

        let clampedFrame = NSRect(x: x, y: y, width: clampedW, height: clampedH)

        window.setFrame(clampedFrame, display: false, animate: false)
    }

    /// Stable per-doc name. Untitled docs share one bucket so they all use the default layout.
    static func keyName(for doc: NSDocument) -> String {
        guard let url = doc.fileURL else { return "DocWindow-untitled" }

        if let stable = stableIdentityKey(for: url) {
            return "DocWindow-\(stable)"
        } else {
            // Fallback: based on standardized path (won’t survive moves/renames, but deterministic)
            return "DocWindow-path-\(hashHex(url.standardizedFileURL.path))"
        }
    }

    /// Try to build a move/rename-resistant identity from the file + volume IDs.
    private static func stableIdentityKey(for url: URL) -> String? {
        do {
            let vals = try url.resourceValues(forKeys: [.fileResourceIdentifierKey, .volumeIdentifierKey])
            guard let fid = vals.fileResourceIdentifier, let vid = vals.volumeIdentifier else { return nil }
            return "id-\(hashHex("\(vid)|\(fid)"))"
        } catch { return nil }
    }

    static func migrateSavedFrame(from old: String, to new: String) {
        let defaults = UserDefaults.standard
        let oldKey = "NSWindow Frame \(old)"
        let newKey = "NSWindow Frame \(new)"
        if let v = defaults.string(forKey: oldKey) {
            defaults.set(v, forKey: newKey)
        }
    }

    private static func hashHex(_ s: String) -> String {
        let data = Data(s.utf8)
        #if canImport(CryptoKit)
        let digest = SHA256.hash(data: data)
        return digest.map { String(format: "%02x", $0) }.joined()
        #else
        // Deterministic FNV-1a 64-bit fallback
        var h: UInt64 = 0xcbf29ce484222325
        for b in data { h ^= UInt64(b); h &*= 0x100000001b3 }
        return String(format: "%016llx", h)
        #endif
    }
}
