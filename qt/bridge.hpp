/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <QWebEngineFrame>
#include <QWebEngineView>
#include <QObject>
#include <QStringList>
#include <QPointer>
#include <QVariant>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include "Document.hpp"
#include "WebView.hpp"

// Qt ⇄ JavaScript bridge.  Bridge is attached to a QWebEnginePage
// (via QWebChannel) and brokers messages between the page's JS and
// the rest of CODA.  The web view is taken as the base Qt type;
// CODA-specific methods (presentation full-screen, monitor exchange)
// are reached via qobject_cast at their call sites.
class QFileDialog;

class Bridge : public QObject
{
    Q_OBJECT

    coda::DocumentData& _document;
    QPointer<WebView> _owner;
    QWebEngineView* _webView;
    // The frame of _webView's page that shows this document, when it is not the page itself.
    std::optional<QWebEngineFrame> _frame;

    // The window of a bridge for an editor frame (with _frame set) is its account window:
    void closeAccountWindow();
    int _closeNotificationPipeForForwardingThread[2];
    std::thread _app2js;
    bool _modified = false;
    // How many times we have reloaded the page because the server was still
    // cleaning up the previous use of this document when we tried to load it.
    int _docUnloadingRetries = 0;
    // true from a load retry until the reloaded page connects.
    bool _retryingLoad = false;
    // true from JS-side SAVESTARTED until the JS-side SAVECOMPLETED:
    // that brackets both the .uno:Save round-trip and (for remote
    // docs) the JS-driven collab.uploadFile POST that pushes the
    // just-saved bytes to the integrator.  Watched by close-handlers
    // so they don't prompt about "unsaved changes" during the window
    // where core's status indicator has already gone away but the
    // save is not actually finished.
    bool _saveInFlight = false;
    // true from opening the Save As dialog until it is rejected, the saveas fails in the kit, the
    // loaddocument rebind, or, for a remote document, the kit has written the copy.  Kept apart
    // from _saveInFlight so an autosave's SAVECOMPLETED while the dialog is open does not end the
    // Save As.
    bool _saveAsInFlight = false;
    // One-shot callback to run when both flags above are false again,
    // told whether the save succeeded.  Used by closeEvent paths to
    // defer the window-close until the in-flight save has fully
    // completed.
    std::function<void(bool)> _onSaveComplete;
    // A close waits on _onSaveComplete, see closeWaitsForSave.
    bool _closeWaitsForSave = false;

    // Sticky flag set on the first close click: tells the next
    // re-entry of the host window's closeEvent that the save-if-dirty
    // step (driven by _saveAndClose in JS) has already run, so the
    // re-entry can proceed straight to teardown.
    bool _readyToClose = false;
    bool _detached = false;

    // true when this bridge goes away while the document stays loaded under its appDocId.
    bool _keepDocumentLoaded = false;

    // The bridge of a secondary view of a document, which shares the appDocId of the first view.
    // The callbacks of the document go to the first view's bridge, and the document is the
    // first view's to end.
    const bool _secondaryView;

    // The temporary copy of a remote document. It is removed with this bridge.
    QString _remoteCopyPath;

    // The file name that the server gives the remote document:
    QString _remoteDocumentName;

    // Whether the page of an editor frame has ended its local session (through BYE or
    // switchToServerMode), so that its appDocId has no document to rejoin:
    bool _localSessionEnded = false;

    // aiChange is "aiconfigured", "aikeymissing" or empty.
    std::function<void(bool saved, const std::string& aiChange)> _onSettingsClosed;

    // Whether the page may send a command. Every command is allowed when no function is set.
    std::function<bool(std::string_view command)> _isAllowedCommand;

    // The key is the name of a query item, and the value is the engine's answer as JSON.
    std::map<QString, QByteArray> _engineSettings;
    void rememberEngineSettings(const QByteArray& message);

    // The Save dialog of a Save As while it is open.
    QPointer<QFileDialog> _saveDialog;

    // Raises and activates the open Save dialog; false when none is open.
    bool raiseSaveDialog();
    void showSaveAsView();
    // Asks for a name in the chosen format, an extension such as "docx":
    // label names the dialog's filter, currentFormat is the format the
    // document is loaded in, empty when unknown, and extensions are the
    // ones the engine has filters for.
    void saveDocumentAs(const QString& format, const QString& label,
                        const QString& currentFormat, const QStringList& extensions);
    void createAndStartMessagePumpThread();
    // Reconnect and load the document again after the server rejected the load
    // because the previous use of the same document was still being unloaded.
    void retryLoadAfterUnloading();

    void closeSnackbar();

    void finishSave(bool saved);
    void finishSaveAs(bool saved);
    void runSaveCompleteCallback(bool saved);
    void closeWhenReady();
    // Save As for the close of a draft: close once saved, or stop the close when the Save As
    // does not end in a saved file.
    void saveAsAndClose();


public:
    explicit Bridge(QObject* parent, WebView* owner, coda::DocumentData& document,
                    QWebEngineView* webView, bool secondaryView = false);

    ~Bridge() override;

    // The start of the path of the working copy of a document opened from a server.
    static QString remoteCopyPathPrefix();

    // Run the page's JavaScript in frame instead of the page's main frame.
    void setFrame(const QWebEngineFrame& frame) { _frame = frame; }

    void setOnSettingsClosed(
        std::function<void(bool saved, const std::string& aiChange)> callback)
    {
        _onSettingsClosed = std::move(callback);
    }

    void setAllowedCommands(std::function<bool(std::string_view command)> isAllowed)
    {
        _isAllowedCommand = std::move(isAllowed);
    }

    const std::map<QString, QByteArray>& engineSettings() const { return _engineSettings; }

    // TODO: move these to webview...
    // Helper: post JavaScript code safely on GUI thread
    void evalJS(const std::string& script);

    // send Online → JS
    void send2JS(const std::vector<char>& buffer);

    /// True while a user-initiated .uno:Save is in flight (between
    /// the JS-side SAVESTARTED hand-off and the COMMANDRESULT, plus -
    /// for remote docs - the subsequent integrator upload), or while a
    /// Save As is pending.  Close handlers consult this so they don't
    /// show the "unsaved changes" prompt during the window after core's
    /// "Saving..." status indicator has gone away but the dispatch has
    /// not yet round-tripped back through the COMMANDRESULT path.
    bool isSaveInFlight() const { return _saveInFlight || _saveAsInFlight; }

    /// Register a one-shot callback to run when the in-flight save
    /// completes, told whether it succeeded.  Replaces any previously
    /// registered callback.  If no save is in flight, the callback
    /// is invoked immediately.
    void onSaveComplete(std::function<void(bool)> callback);

    /// Ask the page to save the document and leave it open, and run the callback when the
    /// save result comes back, whether the save succeeded or not. Returns false when a save
    /// or a callback is already outstanding, in which case the callback is not taken.
    bool requestSave(std::function<void(bool)> onComplete);

    /// A close waits for the save in flight: the page shows its busy modal meanwhile, and its
    /// close prompt when the save fails. Runs then with whether the save succeeded. A second
    /// close while the first waits is dropped.
    void closeWaitsForSave(std::function<void(bool saved)> then);

    /// Announce an orderly close to the per-document collab broker
    /// by asking the page's JS to send {"type":"bye"} on its
    /// WebSocket.  Must be called from the host window's closeEvent
    /// while the bridge is still alive.  No-op for local-only docs.
    void sendCollabBye();

    /// True after _saveAndClose has run for this close click; the
    /// host window's closeEvent re-entry uses this to skip the
    /// save-if-dirty path and proceed with teardown.
    bool isReadyToClose() const { return _readyToClose; }

    /// Release the connection to the in-process server after the renderer that drove this
    /// view died. The document stays loaded under its appDocId.
    void detachFromView();

    /// True from the moment the connection to the in-process server is released until
    /// a new one is established. The document stays loaded in the engine throughout.
    bool isDetached() const { return _detached; }

    /// Take the reattaching side of the next HULLO: allocate a fresh socket and rejoin
    /// the document already loaded under this bridge's appDocId.
    void markDetached() { _detached = true; }

    /// Leave the document loaded when this bridge is destroyed.
    void keepDocumentLoaded() { _keepDocumentLoaded = true; }

    /// Set _readyToClose so that the next closeEvent re-entry
    /// proceeds with teardown.  Used by the save-in-flight defer
    /// path to skip the save-if-dirty round-trip on the re-entry.
    void markReadyToClose() { _readyToClose = true; }

    /// Ask the page-JS to save if dirty and then post a CLOSE_WINDOW
    /// message back, which the cool slot below turns into an actual
    /// window close.
    void saveAndClose();

    /// Show the indeterminate progress snackbar in the document's web view.
    void showProgressSnackbar();

    /// The print PDF is ready at pdfPath: close the snackbar and open the
    /// print dialog. Runs on the GUI thread.
    void onPrintExportReady(const QString& pdfPath);

    /// The export-as result is ready at filePath: close the snackbar and
    /// ask the user where to save it. Runs on the GUI thread.
    void onSaveExportReady(const QString& filePath);

    /// The export failed: close the snackbar and show a warning. Runs on
    /// the GUI thread.
    void onExportFailed();

    bool isModified() const { return _modified; }

public slots: // called from JavaScript
    // Called from JS via window.postMobileMessage
    void debug(const QString& msg);
    // Called from JS via window.postMobileError
    void error(const QString& msg);
    /**
    * Called from JS via window.postMobileMessage()
    *
    * If the function has a meaningful reply for JavaScript, return a valid QVariant holding a
    * QString — this arrives in JS as that string. Otherwise return an *invalid* QVariant (e.g.
    * `return {}` or `return QVariant{}`); the Qt-to-JS marshaller converts an invalid QVariant to
    * the JavaScript value **undefined**.
    */
    QVariant cool(const QString& msg);

    /// Return all persistent prefs as a single flat JSON object
    /// (string keys, string values).  The JS side calls this once
    /// at WebChannel connect to populate its pref cache in one
    /// synchronous-from-JS'-view shot; subsequent get() reads hit
    /// the cache instead of round-tripping here.
    QString getAllPrefs();

    /// Persist @key = @value across CODA invocations.  Writes
    /// through to the prefs file so the next getAllPrefs() (on any
    /// webview) sees it.
    void setPref(const QString& key, const QString& value);

    /// Return WOPI connection params (wopiSrc, accessToken,
    /// coolServer, coolPath) for a remote document as a JSON object
    /// string, or the empty string for a local-only doc.  Called by
    /// the page-JS bootstrap to decide whether to open the collab
    /// WebSocket and fetch the document body before the standard
    /// load flow runs.
    QString getRemoteInfo();

    /// Decode @base64Bytes and write them to a fresh temp file
    /// preserving the extension of @filename, set
    /// _document._fileURL to the resulting path, and return that
    /// path so the page-JS can advance the standard load flow.
    /// Used by remote-doc bootstrap after the JS-side collab fetch
    /// gives us the bytes.
    QString writeRemoteDocFile(const QString& filename,
                               const QString& base64Bytes);

    /// Read _document._fileURL bytes (the file LOKit just wrote on
    /// a successful .uno:Save) and return them base64-encoded so
    /// the page-JS upload path can POST them through the collab
    /// /cool/collab/put endpoint.  Returns the empty string when
    /// there is no remote document or the file cannot be read.
    QString readLocalDocBytes();

    /// JS-side notification that a save (and, for remote docs,
    /// the subsequent integrator upload) has finished.  Clears
    /// _saveInFlight and runs any pending _onSaveComplete callback
    /// (e.g. a deferred window-close).
    void saveCompleted();
};

namespace coda
{
/// Make bridge reachable under the given app document id. An id of 0 is
/// ignored.
void registerBridge(unsigned appDocId, Bridge* bridge);

/// Drop every registration that points at bridge.
void unregisterBridge(Bridge* bridge);

/// Run fn(bridge) on the GUI thread for the document with the given app
/// document id. Safe to call from any thread. Returns true when the call was
/// queued, false when no bridge is registered under the id. A bridge
/// destroyed before the queued call runs drops the call.
bool invokeOnBridge(unsigned appDocId, std::function<void(Bridge&)> fn);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
