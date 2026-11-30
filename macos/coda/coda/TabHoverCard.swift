/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

import AppKit

/**
 * The icon of the document type at the right side of a document's tab.
 *
 * The icon itself takes no mouse events, because the scrolling with the mouse wheel stops any
 * time the pointer is over a view that takes them. It watches the pointer on the whole tab
 * around it instead, through a tracking area on the tab, so that the card with the image of the
 * document shows when the pointer rests on the tab.
 */
final class TabAccessoryView: NSImageView {
    /// The document whose tab holds this view. The tab bar belongs to the window in front, which
    /// is another document's window while this tab is in the background.
    weak var document: Document?

    private var trackingArea: NSTrackingArea?
    private weak var trackedTab: NSView?

    override func hitTest(_ point: NSPoint) -> NSView? {
        return nil
    }

    // The tab bar moves this view into the tab bar of whichever window of the group is in front.
    override func viewWillMove(toSuperview newSuperview: NSView?) {
        super.viewWillMove(toSuperview: newSuperview)
        stopTracking()
        TabHoverCard.shared.tabWentAway(self)
    }

    override func viewDidMoveToSuperview() {
        super.viewDidMoveToSuperview()
        updateTracking()
    }

    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        updateTracking()
        DispatchQueue.main.async { [weak self] in
            self?.updateTracking()
        }
    }

    // The views around this one get their size only when the tab bar is laid out, and the tab
    // bar is laid out again when a tab is added, closed or moved. So the tab is looked for again
    // each time this view is placed.
    override func setFrameOrigin(_ newOrigin: NSPoint) {
        super.setFrameOrigin(newOrigin)
        updateTracking()
    }

    override func layout() {
        super.layout()
        updateTracking()
    }

    override func mouseEntered(with event: NSEvent) {
        // Before the tab bar is laid out, the tracking area can be on a view that holds several
        // tabs. So the tab is looked for again, and the card is for this tab only when the
        // pointer is on it.
        updateTracking()
        guard let rect = tabRectOnScreen, rect.contains(NSEvent.mouseLocation) else { return }
        TabHoverCard.shared.pointerEntered(self)
    }

    override func mouseExited(with event: NSEvent) {
        TabHoverCard.shared.pointerExited(self)
    }

    /// The tab in screen coordinates, or this view when the tab is not known.
    var tabRectOnScreen: NSRect? {
        return TabAccessoryView.rectOnScreen(of: trackedTab ?? self)
    }

    /// True when this is the selected tab of its tab bar, so its document is on show.
    var isSelectedTab: Bool {
        guard let window = window else { return false }
        return document?.windowControllers.first?.window === window
    }

    /// Put the tracking area on the tab that holds this view, unless it is there already.
    private func updateTracking() {
        guard window != nil, let tab = enclosingTab() else {
            stopTracking()
            return
        }
        if tab === trackedTab {
            return
        }
        stopTracking()
        var options: NSTrackingArea.Options = [.mouseEnteredAndExited, .activeInKeyWindow,
                                               .inVisibleRect]
        // A tracking area put on a tab that has the pointer on it reports the pointer leaving.
        if let rect = TabAccessoryView.rectOnScreen(of: tab), rect.contains(NSEvent.mouseLocation) {
            options.insert(.assumeInside)
        }
        let area = NSTrackingArea(rect: .zero, options: options, owner: self, userInfo: nil)
        tab.addTrackingArea(area)
        trackingArea = area
        trackedTab = tab
    }

    private func stopTracking() {
        if let area = trackingArea {
            trackedTab?.removeTrackingArea(area)
        }
        trackingArea = nil
        trackedTab = nil
    }

    /// The tab is the nearest enclosing view that is at least three times as wide as this one.
    /// AppKit gives no public access to the view of a tab, and the views between this one and
    /// the tab are about as wide as this one.
    private func enclosingTab() -> NSView? {
        if bounds.width <= 0 {
            return nil
        }
        var view = superview
        while let candidate = view {
            if candidate.bounds.width >= 3 * bounds.width {
                return candidate
            }
            view = candidate.superview
        }
        return nil
    }

    private static func rectOnScreen(of view: NSView) -> NSRect? {
        guard let window = view.window else { return nil }
        return window.convertToScreen(view.convert(view.bounds, to: nil))
    }
}

/**
 * The card that shows the name and an image of a background document while the pointer rests
 * on its tab.
 *
 * There is one card for the whole app. It shows 500 ms after the pointer comes onto a tab, and
 * moves at once to the next tab the pointer comes onto. It never takes focus or mouse input.
 */
final class TabHoverCard {
    static let shared = TabHoverCard()

    private static let imageSize = NSSize(width: 240, height: 135)
    private static let padding: CGFloat = 8
    private static let titleHeight: CGFloat = 16
    private static let titleGap: CGFloat = 6
    private static let tabGap: CGFloat = 4
    private static let showDelayMilliseconds = 500

    private let panel: NSPanel
    private let titleField: NSTextField
    private let imageView: NSImageView

    private weak var hoveredTab: TabAccessoryView?
    private var pendingShow: DispatchWorkItem?

    private init() {
        let width = TabHoverCard.imageSize.width + 2 * TabHoverCard.padding
        let height = TabHoverCard.padding + TabHoverCard.imageSize.height + TabHoverCard.titleGap
            + TabHoverCard.titleHeight + TabHoverCard.padding

        let panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: width, height: height),
                            styleMask: [.borderless, .nonactivatingPanel],
                            backing: .buffered, defer: true)
        panel.isOpaque = false
        panel.backgroundColor = .clear
        panel.hasShadow = true
        panel.ignoresMouseEvents = true
        panel.level = .popUpMenu
        panel.hidesOnDeactivate = true
        panel.isReleasedWhenClosed = false
        panel.collectionBehavior = [.transient, .ignoresCycle, .fullScreenAuxiliary]

        // The colours are the system ones, so the card follows the light or dark appearance.
        let box = NSBox(frame: NSRect(x: 0, y: 0, width: width, height: height))
        box.boxType = .custom
        box.titlePosition = .noTitle
        box.cornerRadius = 6
        box.borderWidth = 1
        box.borderColor = .separatorColor
        box.fillColor = .windowBackgroundColor
        box.contentViewMargins = .zero

        let imageView = NSImageView(frame: NSRect(x: TabHoverCard.padding, y: TabHoverCard.padding,
                                                  width: TabHoverCard.imageSize.width,
                                                  height: TabHoverCard.imageSize.height))
        // A slide or page of another shape is fitted inside the frame and centred.
        imageView.imageScaling = .scaleProportionallyUpOrDown
        imageView.imageAlignment = .alignCenter

        let titleField = NSTextField(labelWithString: "")
        titleField.frame = NSRect(x: TabHoverCard.padding,
                                  y: TabHoverCard.padding + TabHoverCard.imageSize.height
                                     + TabHoverCard.titleGap,
                                  width: TabHoverCard.imageSize.width,
                                  height: TabHoverCard.titleHeight)
        titleField.font = .systemFont(ofSize: NSFont.smallSystemFontSize)
        titleField.textColor = .labelColor
        titleField.lineBreakMode = .byTruncatingMiddle
        titleField.maximumNumberOfLines = 1

        box.contentView?.addSubview(titleField)
        box.contentView?.addSubview(imageView)
        panel.contentView = box
        self.panel = panel
        self.titleField = titleField
        self.imageView = imageView

        let center = NotificationCenter.default
        // Clicking a tab makes its window the main one.
        center.addObserver(forName: NSWindow.didBecomeMainNotification, object: nil,
                           queue: .main) { [weak self] _ in
            self?.hide()
        }
        center.addObserver(forName: NSWindow.didResignMainNotification, object: nil,
                           queue: .main) { [weak self] note in
            guard let window = note.object as? NSWindow else { return }
            self?.requestThumbnail(of: window)
        }
        center.addObserver(forName: NSApplication.didResignActiveNotification, object: nil,
                           queue: .main) { [weak self] _ in
            self?.hide()
        }
        // A context menu on a tab, or any other menu.
        center.addObserver(forName: NSMenu.didBeginTrackingNotification, object: nil,
                           queue: .main) { [weak self] _ in
            self?.hide()
        }
    }

    func pointerEntered(_ tab: TabAccessoryView) {
        hoveredTab = tab
        pendingShow?.cancel()
        pendingShow = nil

        if panel.isVisible {
            show(tab)
            return
        }

        let run = DispatchWorkItem { [weak self, weak tab] in
            self?.pendingShow = nil
            guard let tab = tab, self?.hoveredTab === tab else { return }
            self?.show(tab)
        }
        pendingShow = run
        DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(TabHoverCard.showDelayMilliseconds),
                                      execute: run)
    }

    func pointerExited(_ tab: TabAccessoryView) {
        if hoveredTab === tab {
            hide()
        }
    }

    /// The tab is closed, or moves to another tab bar.
    func tabWentAway(_ tab: TabAccessoryView) {
        pointerExited(tab)
    }

    func hide() {
        pendingShow?.cancel()
        pendingShow = nil
        hoveredTab = nil
        panel.orderOut(nil)
    }

    /// The selected tab has no card, and neither has a tab whose document has sent no image yet.
    private func show(_ tab: TabAccessoryView) {
        guard !tab.isSelectedTab,
              let document = tab.document,
              let image = document.tabThumbnail,
              let tabRect = tab.tabRectOnScreen else {
            panel.orderOut(nil)
            return
        }

        let name = document.displayName ?? ""
        titleField.stringValue = name
        imageView.image = image
        panel.contentView?.setAccessibilityLabel(
            String(format: NSLocalizedString("Preview of %@", comment: "Accessible name of the card that appears while the pointer rests on a document tab, read by screen readers and not shown on screen; %@ is the document's name"), name))

        // Below the tab and lined up with its leading edge, which is the right edge in a
        // right-to-left layout, where the tab bar is mirrored. The card is kept on the screen.
        let x = tab.userInterfaceLayoutDirection == .rightToLeft
            ? tabRect.maxX - panel.frame.width : tabRect.minX
        var origin = NSPoint(x: x, y: tabRect.minY - TabHoverCard.tabGap - panel.frame.height)
        if let visible = (tab.window?.screen ?? NSScreen.main)?.visibleFrame {
            origin.x = min(max(origin.x, visible.minX), visible.maxX - panel.frame.width)
            origin.y = max(origin.y, visible.minY)
        }
        panel.setFrameOrigin(origin)
        panel.orderFront(nil)
    }

    /// A text or spreadsheet document sends an image of what it shows when the user leaves its
    /// window. A presentation or drawing sends the image of its current slide on its own.
    private func requestThumbnail(of window: NSWindow) {
        guard let controller = window.windowController?.contentViewController as? ViewController,
              !controller.isViewDiscarded,
              let webView = controller.webView else { return }
        webView.evaluateJavaScript("window.app?.map?.requestTabThumbnail?.();",
                                   completionHandler: nil)
    }
}
