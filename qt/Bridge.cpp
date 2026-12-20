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

#include <config.h>

#include "bridge.hpp"

#include <COKit/COKit.hxx>

#include <qt/DBusService.hpp>
#include <common/Common.hpp>
#include <common/DraftStore.hpp>
#include <qt/RemoteOpen.hpp>
#include <qt/DocumentOperations.hpp>
#include <qt/QtFilePicker.hpp>
#include <wsd/DocumentBroker.hpp>
#include <net/FakeSocket.hpp>
#include <common/FailurePage.hpp>
#include <common/FileExtensions.hpp>
#include <common/FileUtil.hpp>
#include <common/HyperlinkPolicy.hpp>
#include <common/Log.hpp>
#include <common/MobileApp.hpp>
#include <common/Protocol.hpp>
#include <common/RecoveredDocuments.hpp>
#include <common/Uri.hpp>
#include <qt/QtClipboard.hpp>
#include <qt/qt.hpp>
#include <common/Util.hpp>
#include <qt/StandaloneWindow.hpp>
#include <qt/TabManager.hpp>
#include <qt/TabbedWindow.hpp>
#include <qt/WebView.hpp>
#include <qt/WindowUtils.hpp>
#include <common/JsonUtil.hpp>
#include <common/SettingsStorage.hpp>
#include <common/StringVector.hpp>
#include <common/VersionSettings.hpp>
#include <kit/EngineLibrary.hpp>
#include <Poco/Path.h>
#include <Poco/URI.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>

#include <QApplication>
#include <QByteArray>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMainWindow>
#include <QMessageBox>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTemporaryFile>
#include <QTimer>
#include <QSettings>
#include <QUrl>
#include <QWidget>

static const int SHOW_JS_MAXLEN = 300;

namespace
{
    void closeStarterScreen(QPointer<WebView> starter)
    {
        if (starter && starter->isStarterScreen())
        {
            LOG_TRC("Closing starter screen after document action");
            QTimer::singleShot(0, [starter]() {
                if (starter)
                    starter->requestClose();
            });
        }
    }

    // Run openDocument, which opens one or more documents and returns whether it did. A document
    // opened from the starter screen takes the place of the starter's tab: the tab leaves the tab
    // strip in the same change that brings the document there, and closes after that.
    void openInPlaceOfStarter(QPointer<WebView> starter, const std::function<bool()>& openDocument)
    {
        QPointer<TabManager> manager;
        if (starter && starter->isStarterScreen())
            if (auto* window = qobject_cast<TabbedWindow*>(starter->mainWindow()))
                manager = window->manager();
        if (manager)
            manager->setTabLeavingStrip(starter, true);

        if (openDocument())
            closeStarterScreen(starter);
        else if (manager && starter)
            manager->setTabLeavingStrip(starter, false);
    }

    std::string percentDecoded(const std::string& value)
    {
        return QUrl::fromPercentEncoding(QByteArray::fromStdString(value)).toStdString();
    }

    QJsonObject userTemplateToJson(const UserTemplates::Entry& entry)
    {
        QJsonObject result;
        result["id"] = QString::fromStdString(entry.id);
        result["name"] = QString::fromStdString(entry.name);
        result["type"] = QString::fromStdString(entry.type);
        result["path"] = QString::fromStdString(entry.path);
        if (!entry.previewPath.empty())
            result["preview"] =
                QUrl::fromLocalFile(QString::fromStdString(entry.previewPath)).toString();
        return result;
    }

    std::mutex BridgeRegistryMutex;
    std::map<unsigned, Bridge*> BridgeRegistry;

    // The files a document links to, the chapters of a master document for example, are named by
    // their real location. Inside a sandbox the app reads a folder outside of its own through the
    // document portal only, under another path, once the user chose that folder. The folders
    // chosen are kept: the real folder and the path the app reads it under.
    constexpr const char* LinkedFoldersKey = "LinkedFolders";

    /// The path the app reads the file with the real path hostPath under, from a folder the user
    /// chose before. Empty when there is none.
    QString readablePathFor(const QString& hostPath)
    {
        QSettings settings;
        settings.beginGroup(LinkedFoldersKey);
        for (const QString& key : settings.childKeys())
        {
            const QString hostFolder = QUrl::fromPercentEncoding(key.toUtf8());
            const QString readableFolder = settings.value(key).toString();
            if (hostPath.startsWith(hostFolder + '/') && QFileInfo(readableFolder).isDir())
            {
                const QString candidate = readableFolder + hostPath.mid(hostFolder.size());
                if (QFileInfo(candidate).isFile())
                    return candidate;
            }
        }
        return QString();
    }

    /// The path the app reads the file at path under: path itself when it exists, otherwise its
    /// place in a folder the user chose before.
    QString readableLocalPath(const QString& path)
    {
        if (QFileInfo::exists(path))
            return path;
        const QString readable = readablePathFor(path);
        return readable.isEmpty() ? path : readable;
    }

    /// Keeps the folder the user chose: its real path and the path the app reads it under.
    void rememberLinkedFolder(const QString& readableFolder)
    {
        std::string hostUri = coda::hostDisplayUriForPath(readableFolder);
        const QString hostFolder =
            hostUri.empty() ? readableFolder : QUrl(QString::fromStdString(hostUri)).toLocalFile();
        QSettings settings;
        settings.beginGroup(LinkedFoldersKey);
        settings.setValue(QString::fromUtf8(QUrl::toPercentEncoding(hostFolder)), readableFolder);
    }

    /// The deepest folder that holds all of the given files.
    QString commonFolder(const QStringList& files)
    {
        if (files.isEmpty())
            return QString();
        QStringList common = QFileInfo(files.first()).absolutePath().split('/');
        for (const QString& file : files)
        {
            const QStringList parts = QFileInfo(file).absolutePath().split('/');
            int count = 0;
            while (count < common.size() && count < parts.size() && common[count] == parts[count])
                ++count;
            common = common.mid(0, count);
        }
        return common.join('/');
    }

    void openHyperlink(const std::string& address)
    {
        std::string checkedAddress = address;
        const QUrl url(QString::fromStdString(address));
        if (url.isLocalFile())
        {
            const QString path = readableLocalPath(url.toLocalFile());
            if (path != url.toLocalFile())
                checkedAddress =
                    QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded).toStdString();
        }

        const HyperlinkPolicy::LinkDecision decision = HyperlinkPolicy::decide(checkedAddress);
        const QString target = QString::fromStdString(decision.target);
        switch (decision.action)
        {
            case HyperlinkPolicy::LinkAction::Refuse:
                break;
            case HyperlinkPolicy::LinkAction::Open:
                QDesktopServices::openUrl(target.startsWith('/') ? QUrl::fromLocalFile(target)
                                                                 : QUrl(target));
                break;
            case HyperlinkPolicy::LinkAction::Reveal:
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(target).absolutePath()));
                break;
        }
    }

    // Each engine command whose answer is remembered, with the name of the query item for its
    // values.
    constexpr std::pair<std::string_view, const char*> EngineSettingsCommands[] = {
        { ".uno:SentenceCheckingPackages", "sentence_checking" },
        { ".uno:RemoteGrammarCheckers", "remote_checkers" },
        { ".uno:TranslationProviders", "translation_providers" },
    };

    bool isEngineSettingsAnswer(std::string_view message)
    {
        if (!message.starts_with("commandvalues:"))
            return false;

        // The command name is near the start of the answer.
        const std::string_view start = message.substr(0, 100);
        for (const auto& [command, queryItem] : EngineSettingsCommands)
            if (start.find(command) != std::string_view::npos)
                return true;
        return false;
    }
} // namespace

void coda::registerBridge(unsigned appDocId, Bridge* bridge)
{
    if (appDocId == 0)
        return;
    std::lock_guard<std::mutex> lock(BridgeRegistryMutex);
    BridgeRegistry[appDocId] = bridge;
}

void coda::unregisterBridge(Bridge* bridge)
{
    std::lock_guard<std::mutex> lock(BridgeRegistryMutex);
    for (auto it = BridgeRegistry.begin(); it != BridgeRegistry.end();)
    {
        if (it->second == bridge)
            it = BridgeRegistry.erase(it);
        else
            ++it;
    }
}

bool coda::invokeOnBridge(unsigned appDocId, std::function<void(Bridge&)> fn)
{
    // The lock is held across the queued post: a bridge being destroyed on
    // the GUI thread first waits here in unregisterBridge, and a call
    // queued before the destruction is discarded with the QObject.
    std::lock_guard<std::mutex> lock(BridgeRegistryMutex);
    const auto it = BridgeRegistry.find(appDocId);
    if (it == BridgeRegistry.end())
        return false;
    Bridge* bridge = it->second;
    QMetaObject::invokeMethod(
        bridge, [bridge, fn = std::move(fn)] { fn(*bridge); }, Qt::QueuedConnection);
    return true;
}

Bridge::Bridge(QObject* parent, WebView* owner, coda::DocumentData& document,
               QWebEngineView* webView, bool secondaryView)
    : QObject(parent)
    , _document(document)
    , _owner(owner)
    , _webView(webView)
    , _closeNotificationPipeForForwardingThread{ -1, -1 }
    , _secondaryView(secondaryView)
{
    if (_secondaryView)
        _keepDocumentLoaded = true;
    else
        coda::registerBridge(_document._appDocId, this);
}

Bridge::~Bridge() {
    coda::unregisterBridge(this);
    // A document with no view of its own is kept loaded on purpose, so closing its
    // last session is not what ends it. Ask for it directly.
    if (!_keepDocumentLoaded)
    {
        closeDetachedDocument(_document._appDocId);
        // The entry lives as long as the document in the app, through any reload of it in the
        // engine.
        ::DocumentData::deallocate(_document._appDocId);
    }

    const bool removeRemoteCopy = !_keepDocumentLoaded && !_remoteCopyPath.isEmpty();
    if (removeRemoteCopy)
        if (!QFile::remove(_remoteCopyPath))
            LOG_WRN("The temporary copy of a remote document could not be removed");

    if (_document._fakeClientFd != -1) {
        fakeSocketClose(_document._fakeClientFd);
    }
    if (_app2js.joinable()) {
        fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
        _app2js.join();
    }
}

void Bridge::sendCollabBye()
{
    // Ask the page-JS to send {"type":"bye"} on its collab WebSocket
    // so the server-side CollabBroker knows the disconnect is orderly
    // and can reclaim itself immediately instead of waiting out its
    // idle grace period.  No-op if the page never opened a collab WS
    // (e.g. a local-only document).
    if (!_document._remoteInfo)
        return;
    evalJS(
        "if (window.collab?.ws?.readyState === 1)"
        "  window.collab.ws.send('{\"type\":\"bye\"}');");
}

void Bridge::createAndStartMessagePumpThread()
{
    // Create pipe for close notifications
    fakeSocketPipe2(_closeNotificationPipeForForwardingThread);

    // Thread pumping Online → JS
    assert(!_app2js.joinable());
    _app2js = std::thread(
        [this]
        {
            ProcUtil::setThreadName("app2js");
            LOG_INF("message pump thread started for appDocId "
                    << _document._appDocId << " on client fd " << _document._fakeClientFd);
            bool unexpectedClose = false;
            bool docUnloading = false;
            while (true)
            {
                struct pollfd pfd[2];
                pfd[0].fd = _document._fakeClientFd;
                pfd[0].events = POLLIN;
                pfd[1].fd = _closeNotificationPipeForForwardingThread[1];
                pfd[1].events = POLLIN;
                if (fakeSocketPoll(pfd, 2, -1) > 0)
                {
                    if (pfd[1].revents & POLLIN)
                    {
                        break; // document closed
                    }
                    if (pfd[0].revents & POLLIN)
                    {
                        ssize_t n = fakeSocketAvailableDataLength(_document._fakeClientFd);
                        if (n == 0)
                        {
                            LOG_TRC("Socket closed #" << _document._fakeClientFd);
                            unexpectedClose = true;
                            break;
                        }
                        std::vector<char> buf(n);
                        fakeSocketRead(_document._fakeClientFd, buf.data(), n);

                        // The server rejects the load when the previous use of
                        // the same document is still being cleaned up, then it
                        // drops the connection. Reload and try again rather than
                        // forwarding the error and letting the window close.
                        const std::string_view message(buf.data(), buf.size());
                        if (message.find("error: cmd=load kind=docunloading") !=
                            std::string_view::npos)
                        {
                            LOG_TRC("Load rejected while the document is still "
                                    "unloading; will reconnect and retry");
                            docUnloading = true;
                            break;
                        }

                        if (message.starts_with("error: cmd=saveas "))
                            QMetaObject::invokeMethod(
                                this, [this] { finishSaveAs(false); }, Qt::QueuedConnection);

                        // The saved file of a remote document is a copy, so its Save As ends here
                        // and the remote document stays unsaved.
                        if (_document._remoteInfo && message.starts_with("saveas: "))
                            QMetaObject::invokeMethod(
                                this, [this] { finishSaveAs(false); }, Qt::QueuedConnection);

                        if (_document._remoteInfo && isEngineSettingsAnswer(message))
                            QMetaObject::invokeMethod(
                                this, [this, answer = QByteArray(buf.data(), buf.size())]
                                { rememberEngineSettings(answer); },
                                Qt::QueuedConnection);

                        send2JS(buf);
                    }
                    if (pfd[0].revents & POLLERR)
                    {
                        LOG_TRC("Socket error #" << _document._fakeClientFd);
                        unexpectedClose = true;
                        break;
                    }
                }
            }
            LOG_INF("closing message pump thread for appDocId "
                    << _document._appDocId << " on client fd " << _document._fakeClientFd
                    << ", the document is unloading: " << docUnloading
                    << ", the close was unexpected: " << unexpectedClose);
            fakeSocketClose(_closeNotificationPipeForForwardingThread[1]);
            _closeNotificationPipeForForwardingThread[1] = -1;
            fakeSocketClose(_document._fakeClientFd);
            _document._fakeClientFd = -1;
            if (docUnloading)
            {
                QMetaObject::invokeMethod(
                    this, [this] { retryLoadAfterUnloading(); }, Qt::QueuedConnection);
            }
            else if (unexpectedClose)
            {
                LOG_WRN("Unexpected closing of message pump thread; closing window now");
                // Post through the owner so Qt drops the call if the WebView is
                // already gone by the time the event loop runs it.
                if (WebView* owner = _owner.data())
                    QMetaObject::invokeMethod(owner, [owner]() { owner->requestClose(); },
                                              Qt::QueuedConnection);
            }
        });
}

void Bridge::rememberEngineSettings(const QByteArray& message)
{
    const QJsonObject answer = QJsonDocument::fromJson(message.mid(message.indexOf('{'))).object();
    const std::string commandName = answer.value("commandName").toString().toStdString();
    const QJsonValue values = answer.value("commandValues");
    for (const auto& [command, queryItem] : EngineSettingsCommands)
    {
        if (commandName != command)
            continue;

        if (values.isObject())
            _engineSettings[queryItem] =
                QJsonDocument(values.toObject()).toJson(QJsonDocument::Compact);
        else if (values.isArray())
            _engineSettings[queryItem] =
                QJsonDocument(values.toArray()).toJson(QJsonDocument::Compact);
    }
}

void Bridge::retryLoadAfterUnloading()
{
    // Up to this many reloads while the previous use of the document keeps
    // unloading. The server frees a closed document in about two seconds, so
    // this back-off comfortably outlasts that.
    constexpr int maxRetries = 10;

    // The pump thread that asked for this retry has finished, so let it join
    // before a fresh one starts.
    if (_app2js.joinable())
        _app2js.join();

    // That pump created a close-notification pipe; its read end is still open.
    if (_closeNotificationPipeForForwardingThread[0] != -1)
    {
        fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
        _closeNotificationPipeForForwardingThread[0] = -1;
    }

    if (_docUnloadingRetries++ >= maxRetries)
    {
        LOG_WRN("Document [" << _document._fileURL.toString() << "] was still unloading after "
                             << maxRetries << " attempts; closing window");
        // The document never loaded, so there is nothing to save; don't let
        // the close try a save round-trip through the failed page.
        _readyToClose = true;
        if (WebView* owner = _owner.data())
            QMetaObject::invokeMethod(
                owner, [owner]() { owner->requestClose(); }, Qt::QueuedConnection);
        return;
    }

    // The reloaded page opens the next socket, as the old page may still send until then.
    _retryingLoad = true;

    // Quadratic back-off, the same shape the browser client uses when it
    // retries on a docunloading error.
    const int delayMs = 500 * _docUnloadingRetries * _docUnloadingRetries;
    LOG_TRC("Document still unloading; reloading to retry (attempt " << _docUnloadingRetries
                                                                     << ") in " << delayMs << "ms");

    // Reloading the page re-runs the startup script, which reconnects the fake
    // socket through the HULLO handler and sends the load request again.
    QPointer<QWebEngineView> webView(_webView);
    QTimer::singleShot(delayMs, this,
                       [webView]
                       {
                           if (webView)
                               webView->reload();
                       });
}

void Bridge::detachFromView()
{
    if (_detached)
        return;
    _detached = true;

    LOG_INF("detaching appDocId " << _document._appDocId << ", client fd "
                                  << _document._fakeClientFd);

    // Mark the document before the socket goes, so the broker never sees an empty
    // session list that it would read as the document having ended. A secondary view leaves
    // the first view's session, which keeps the document.
    if (!_secondaryView)
        if (auto broker = findBrokerByMobileAppDocId(_document._appDocId))
            broker->setDetached(true);

    if (!_app2js.joinable())
        return;

    // Closing the signal end wakes the pump thread, which closes the watched end
    // and the client socket and clears the socket from the document.
    if (_closeNotificationPipeForForwardingThread[0] != -1)
    {
        fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
        _closeNotificationPipeForForwardingThread[0] = -1;
    }
    _app2js.join();
}

void Bridge::evalJS(const std::string& script)
{
    // Ensure execution on GUI thread – queued if needed
    QMetaObject::invokeMethod(
        _webView,
        [_webView = _webView, frame = _frame, script]() mutable
        {
            const QString source = QString::fromStdString(script);
            if (frame)
                frame->runJavaScript(source);
            else
                _webView->page()->runJavaScript(source);
        },
        Qt::QueuedConnection);
}

void Bridge::showProgressSnackbar()
{
    evalJS("if (window.app && window.app.map && window.app.map.uiManager) "
           "window.app.map.uiManager.showProgressBar(window._(''), null, null, -1, false, true);");
}

void Bridge::closeSnackbar()
{
    evalJS("if (window.app && window.app.map && window.app.map.uiManager) "
           "window.app.map.uiManager.closeSnackbar();");
}

void Bridge::onPrintExportReady(const QString& pdfPath)
{
    closeSnackbar();
    showPrintDialog(pdfPath.toStdString(), _webView);
}

void Bridge::onSaveExportReady(const QString& filePath)
{
    closeSnackbar();

    const QFileInfo srcInfo(filePath);
    const QString suggestedName = srcInfo.fileName();

    QFileDialog* dialog = showSaveFileDialog(_webView, QObject::tr("Export As"), suggestedName,
                                             filePath.toStdString(),
                                             [self = QPointer<Bridge>(this)](bool ok)
                                             {
                                                 if (!ok && self)
                                                     self->onExportFailed();
                                             });

    // The dialog deletes itself on close, whichever way it is dismissed;
    // removing the exported file and its private temp directory on
    // destruction covers saving, cancelling, and the dialog going down with
    // its parent window.
    QObject::connect(dialog, &QObject::destroyed,
                     [filePath] { removeExportTempDirectory(filePath.toStdString()); });
}

void Bridge::onExportFailed()
{
    closeSnackbar();
    if (_webView)
        QMessageBox::warning(_webView, QObject::tr("Export Error"),
                             QObject::tr("Failed to export the document."));
}

void Bridge::send2JS(const std::vector<char>& buffer)
{
    if (buffer.empty())
        return;

    const std::string_view bufferView(buffer.data(), buffer.size());

    LOG_TRC_NOFILE(
        "Send to JS: " << COOLProtocol::getAbbreviatedMessage(bufferView));

    // Determine if message is of a binary type
    bool binaryMessage = std::any_of(
        std::begin(COOLProtocol::binaryMessageTypes),
        std::end(COOLProtocol::binaryMessageTypes),
        [&](const char* type) {
            return bufferView.starts_with(type);
        }
    );

    QByteArray base64 = QByteArray(bufferView.data(), bufferView.size()).toBase64();

    std::string pretext = binaryMessage
                              ? "window.TheFakeWebSocket.onmessage({'data': window.atob('"
                              : "window.TheFakeWebSocket.onmessage({'data': window.b64d('";
    const std::string posttext = "')});";

    std::string js = pretext + base64.toStdString() + posttext;

    std::string subjs = js.substr(0, std::min<std::string::size_type>(SHOW_JS_MAXLEN, js.length()));
    if (js.length() > SHOW_JS_MAXLEN)
        subjs += "...";
    LOG_TRC_NOFILE("Evaluating JavaScript: " << subjs);

    evalJS(js);
}

void Bridge::debug(const QString& msg) { LOG_TRC_NOFILE("From JS: debug: " << msg.toStdString()); }

void Bridge::error(const QString& msg) { LOG_TRC_NOFILE("From JS: error: " << msg.toStdString()); }

QString Bridge::getAllPrefs()
{
    return QString::fromStdString(Application::getPrefs().serialize());
}

void Bridge::setPref(const QString& key, const QString& value)
{
    Application::getPrefs().set(key.toStdString(), value.toStdString());
}

QString Bridge::getRemoteInfo()
{
    if (!_document._remoteInfo)
        return {};
    const auto& ri = *_document._remoteInfo;
    QJsonObject obj;
    obj["wopiSrc"] = ri.wopiSrc;
    obj["accessToken"] = ri.accessToken;
    obj["coolServer"] = ri.coolServer;
    obj["coolPath"] = ri.coolPath;
    return QString::fromUtf8(
        QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QString Bridge::remoteCopyPathPrefix()
{
    return QDir::tempPath() + QStringLiteral("/coda-remote-");
}

QString Bridge::writeRemoteDocFile(const QString& filename,
                                   const QString& base64Bytes)
{
    // The extension of the filename from /cool/collab/fetch drives the engine's filter detection.
    const std::string extension = FileUtil::extractFileExtension(filename.toStdString());
    if (!FileUtil::isPlainExtension(extension))
    {
        LOG_WRN("writeRemoteDocFile: extension \"" << extension
                                                    << "\" is not only letters and digits");
        return {};
    }

    if (!FileExtensions::isDocumentExtension(extension))
    {
        LOG_WRN("writeRemoteDocFile: extension \"" << extension << "\" not supported");
        return {};
    }

    const QString ext = QString::fromStdString(extension);
    // The version store excludes this prefix (see initializeVersionStore).
    QTemporaryFile tmp(remoteCopyPathPrefix() + "XXXXXX." + ext);
    if (!tmp.open())
    {
        LOG_ERR("writeRemoteDocFile: cannot open temp file");
        return {};
    }
    const QByteArray bytes =
        QByteArray::fromBase64(base64Bytes.toLatin1());
    if (tmp.write(bytes) != bytes.size())
    {
        LOG_ERR("writeRemoteDocFile: short write to "
                << tmp.fileName().toStdString());
        return {};
    }
    const QString path = tmp.fileName();
    tmp.close();
    tmp.setAutoRemove(false);
    _remoteCopyPath = path;
    _remoteDocumentName = filename;

    _document._fileURL = Poco::URI(Poco::Path(path.toStdString()));
    LOG_TRC("writeRemoteDocFile: wrote " << bytes.size()
            << " bytes to " << path.toStdString());
    return path;
}

QString Bridge::readLocalDocBytes()
{
    const std::string localPath = _document._fileURL.getPath();
    QFile file(QString::fromStdString(localPath));
    if (!file.open(QIODevice::ReadOnly))
    {
        LOG_ERR("readLocalDocBytes: cannot read " << localPath);
        return {};
    }
    const QByteArray bytes = file.readAll();
    return QString::fromLatin1(bytes.toBase64());
}

void Bridge::saveCompleted()
{
    finishSave(true);
}

void Bridge::finishSave(bool saved)
{
    _saveInFlight = false;
    LOG_TRC_NOFILE("Bridge::finishSave: _saveInFlight=false, saved=" << saved);
    runSaveCompleteCallback(saved);
}

void Bridge::finishSaveAs(bool saved)
{
    _saveAsInFlight = false;
    LOG_TRC_NOFILE("Bridge::finishSaveAs: _saveAsInFlight=false, saved=" << saved);
    runSaveCompleteCallback(saved);
}

void Bridge::runSaveCompleteCallback(bool saved)
{
    if (!isSaveInFlight() && _onSaveComplete)
    {
        // Move out before invoking so a handler that schedules a new
        // close (which re-checks isSaveInFlight) sees a clean slate.
        auto cb = std::move(_onSaveComplete);
        _onSaveComplete = nullptr;
        cb(saved);
    }
}

void Bridge::onSaveComplete(std::function<void(bool)> callback)
{
    if (!isSaveInFlight())
    {
        if (callback)
            callback(true);
        return;
    }
    _onSaveComplete = std::move(callback);
}

bool Bridge::requestSave(std::function<void(bool)> onComplete)
{
    if (isSaveInFlight() || _onSaveComplete)
        return false;

    _onSaveComplete = std::move(onComplete);
    // The page raises SAVESTARTED over the web channel, which can land after this call
    // returns, so the flag is raised here as well. A close clicked in the meantime then
    // waits for this save instead of asking about unsaved changes.
    _saveInFlight = true;
    LOG_TRC_NOFILE("Bridge::requestSave: _saveInFlight=true");
    // The page answers with SAVECOMPLETED or SAVEFAILED when the save finishes, or with
    // SAVECOMPLETED at once when there is nothing to save, and the fallback answers for a
    // page that has no map, so the callback always runs.
    evalJS("if (window.app && window.app.map) window.app.map._saveQuietlyForNativeHost();"
           "else window.postMobileMessage('SAVECOMPLETED');");
    return true;
}

void Bridge::closeWaitsForSave(std::function<void(bool)> then)
{
    // A second wait would push a second override cursor that nothing ever pops.
    if (_closeWaitsForSave)
        return;
    _closeWaitsForSave = true;
    // Busy cursor for immediate feedback: the in-page busy modal paints with a delay and may
    // never appear on a fast finish.
    QApplication::setOverrideCursor(Qt::WaitCursor);
    evalJS("if (window.app && window.app.map)"
           "  window.app.map.fire('showbusy', {label: window._('Saving...')});");
    saveAndClose();
    onSaveComplete([self = QPointer<Bridge>(this), then = std::move(then)](bool saved) mutable {
        QApplication::restoreOverrideCursor();
        if (!self)
            return;
        self->_closeWaitsForSave = false;
        // The busy modal must not hang behind the page's prompt for a failed save.
        self->evalJS("if (window.app && window.app.map) window.app.map.fire('hidebusy');");
        // Not for a draft: its Save As may have been cancelled, and the re-entry must
        // prompt instead of closing unsaved.
        if (saved && !(self->_owner && self->_owner->isDraft()))
            self->markReadyToClose();
        // Deferred: a close in then destroys this bridge, which the save result runs in.
        QTimer::singleShot(0, self.data(), [then = std::move(then), saved]() { then(saved); });
    });
}

void Bridge::closeWhenReady()
{
    _readyToClose = true;
    if (WebView* owner = _owner.data())
        QMetaObject::invokeMethod(
            owner, [owner]() { owner->requestClose(); }, Qt::QueuedConnection);
    else if (_frame) {
        closeAccountWindow();
    }
}

void Bridge::saveAndClose()
{
    // A remote document goes through the page even when clean: its save also uploads. A draft
    // goes through it too, as only the page knows whether the draft was ever changed.
    if (!_modified && !_document._remoteInfo && !(_owner && _owner->isDraft()))
    {
        LOG_TRC_NOFILE("Bridge::saveAndClose: unmodified, closing without a save");
        closeWhenReady();
        return;
    }
    static constexpr char script[] =
        "if (window.app && window.app.map "
        "    && typeof window.app.map._saveAndClose === 'function')"
        "  window.app.map._saveAndClose();"
        "else window.postMobileMessage('CLOSE_WINDOW');";
    if (_frame) {
        // An editor frame that no longer shows CODA's page cannot answer (the script throws there,
        // so its result is not true), and then its account window closes at once:
        _frame->runJavaScript(
            QString::fromLatin1(script) + QStringLiteral("true"),
            [self = QPointer<Bridge>(this)](QVariant const & answered) {
                if (self && !answered.toBool()) {
                    self->_readyToClose = true;
                    self->closeAccountWindow();
                }
            });
    } else {
        evalJS(script);
    }
}

void Bridge::closeAccountWindow() {
    QWidget * window = _webView->window();
    QMetaObject::invokeMethod(window, [window]() { window->close(); }, Qt::QueuedConnection);
}

void Bridge::saveAsAndClose()
{
    // The page asked for the Save dialog of the draft just before this, so the Save As is
    // in flight until that dialog ends.
    QPointer<Bridge> self = this;
    onSaveComplete(
        [self](bool)
        {
            if (!self || !self->_owner)
                return;
            if (self->_owner->isDraft())
            {
                self->_owner->closeCancelled();
                return;
            }
            // The Save As has just written the document, so the close needs no second save.
            self->closeWhenReady();
        });
}

bool Bridge::raiseSaveDialog()
{
    if (!_saveDialog)
        return false;
    _saveDialog->raise();
    _saveDialog->activateWindow();
    return true;
}

void Bridge::showSaveAsView()
{
    if (raiseSaveDialog())
        return;
    evalJS("if (window.app && window.app.map && window.app.map.backstageView)"
           "  window.app.map.backstageView.show('saveas');"
           "else console.error('Save As: no backstage view to pick the format in');");
}

void Bridge::saveDocumentAs(const QString& format, const QString& label,
                            const QString& currentFormat, const QStringList& extensions)
{
    if (raiseSaveDialog())
        return;

    _saveAsInFlight = true;
    LOG_TRC_NOFILE("Bridge::saveDocumentAs: _saveAsInFlight=true");

    const QUrl docUrl(QString::fromStdString(_document._fileURL.toString()));
    const QString docPath = docUrl.isLocalFile() ? docUrl.toLocalFile() : docUrl.toString();
    const QFileInfo docInfo(docPath);
    // A recovered document without an original loads from the copy of the emergency save, and
    // is offered under its title.
    const std::optional<RecoveredDocuments::Document> recovered =
        RecoveredDocuments::Registry::instance().find(_document._fileURL.getPath());
    const bool recoveredWithoutOriginal = recovered && recovered->originalUri.empty();
    QString baseName = docInfo.completeBaseName().isEmpty() ? QStringLiteral("document")
                                                            : docInfo.completeBaseName();
    if (recoveredWithoutOriginal)
        baseName = QFileInfo(QString::fromStdString(
                                 RecoveredDocuments::nameWithoutOriginal(*recovered)))
                       .completeBaseName();
    if (QString const remoteBaseName =QFileInfo(_remoteDocumentName).completeBaseName();
        !remoteBaseName.isEmpty())
    {
        baseName = remoteBaseName;
    }

    // The format was chosen before this dialog, so it offers one filter and
    // proposes a name in that extension. The confirmed name is never
    // rewritten, under any picker: under flatpak, the app's main build, the
    // xdg-desktop-portal FileChooser binds the exact name the user confirms
    // and has no suffix step, so the widget dialog gets none either. The
    // portal also refuses a nameless filter.
    const QString filterName = label.isEmpty() ? format.toUpper() : label;
    const QString fileFilter = caseInsensitiveNameFilter(
        filterName + QStringLiteral(" (*.") + format + QStringLiteral(")"));
    const QString suggestedName = baseName + QStringLiteral(".") + format;

    // A draft lives in the drafts folder, and the folder of the copy belongs to the engine, so
    // their Save As starts in home.
    QString startFolder = QDir::homePath();
    if (docUrl.isLocalFile() && !(_owner && _owner->isDraft()) && !recoveredWithoutOriginal)
    {
        const QString hostUri = QString::fromStdString(coda::hostDisplayUriForPath(docPath));
        const QString docFolder = hostUri.isEmpty()
                                      ? docInfo.absolutePath()
                                      : QFileInfo(QUrl(hostUri).toLocalFile()).absolutePath();
        const QString tempFolder = QDir::tempPath();
        if (docFolder != tempFolder && !docFolder.startsWith(tempFolder + '/') &&
            QFileInfo(docFolder).isDir())
            startFolder = docFolder;
    }

    QFileDialog* dialog = new QFileDialog(
        _webView,
        QObject::tr("Save Document"),
        QDir(startFolder).filePath(suggestedName),
        fileFilter);

    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOption(QFileDialog::HideNameFilterDetails);

    // setDirectory passes the folder to the portal as it is, and the portal opens it even when
    // the sandbox cannot see it.
    dialog->setDirectory(startFolder);
    dialog->selectFile(suggestedName);

    _saveDialog = dialog;
    // A finished dialog stays alive until its deferred delete, and it must
    // not swallow the next Save As.
    QObject::connect(dialog, &QDialog::finished, this, [this] { _saveDialog.clear(); });

    // The dialog does not block the page, so the document and its socket are
    // read when the name is confirmed, not when the dialog opens.
    QObject::connect(
        dialog, &QFileDialog::fileSelected,
        [self = QPointer<Bridge>(this), format, label, filterName, currentFormat,
         extensions](const QString& destPath)
        {
            if (!self)
                return;

            // A refused name ends the Save As without a save.
            const auto refuse = [self](const QString& text)
            {
                auto* box = new QMessageBox(QMessageBox::Warning, QObject::tr("Save As"), text,
                                            QMessageBox::Ok, self->_webView);
                box->setAttribute(Qt::WA_DeleteOnClose);
                box->open();
                self->finishSaveAs(false);
            };

            // Cleaned, so a typed "//dir/x.odt" is one path. Built from a
            // path, so a '#' or '?' in the name stays in it.
            const QString cleanedPath = QDir::cleanPath(QFileInfo(destPath).absoluteFilePath());
            const Poco::URI destUri(Poco::Path(cleanedPath.toStdString()));

            // A file in the drafts folder is deleted behind the user's back: on
            // discard, or at the next start once it is marked. Keep the Save As
            // open until a place outside it is chosen.
            if (drafts::contains(destUri.getPath()))
            {
                QMetaObject::invokeMethod(
                    self,
                    [self, format, label, currentFormat, extensions]
                    {
                        if (!self)
                            return;
                        QMessageBox::warning(
                            self->_webView, QObject::tr("Save Document"),
                            QObject::tr("This folder holds the drafts and is cleaned up "
                                        "automatically. Choose another location."));
                        self->saveDocumentAs(format, label, currentFormat, extensions);
                    },
                    Qt::QueuedConnection);
                return;
            }

            if (FileUtil::hostPathOfTarget(destUri.getPath())
                == FileUtil::hostPath(self->_document._fileURL.getPath()))
            {
                if (RecoveredDocuments::Registry::instance().find(
                        self->_document._fileURL.getPath()))
                {
                    // The save of a recovered document asked for a file, and the user picked
                    // its own, so this save names the file. The document stays loaded after
                    // it, so the format has to be the one that the name stands for.
                    if (QFileInfo(cleanedPath).suffix().compare(format, Qt::CaseInsensitive) != 0)
                    {
                        refuse(QObject::tr("The document is open under this name. To save it as "
                                           "%1, choose another name.")
                                   .arg(filterName));
                        return;
                    }
                    const std::string saveasCmd =
                        "saveas url=" + self->_document._fileURL.toString() +
                        " format=" + format.toStdString() + " takeownership=true";
                    fakeSocketWriteQueue(self->_document._fakeClientFd, saveasCmd.c_str(),
                                         saveasCmd.size());
                    return;
                }

                // A saveas onto the open document reuses its DocumentBroker and
                // breaks it, so only a save in the current format is possible.
                // An empty format is unknown, and may differ from the card's.
                if (currentFormat.isEmpty())
                {
                    refuse(QObject::tr("The document is open under this name. Choose another "
                                       "name."));
                    return;
                }
                if (format != currentFormat)
                {
                    refuse(QObject::tr("The document is open under this name. To save it as "
                                       "%1, choose another name.")
                               .arg(filterName));
                    return;
                }

                // No loaddocument follows a plain save; its SAVECOMPLETED ends it instead.
                self->_saveInFlight = true;
                self->_saveAsInFlight = false;
                const std::string saveCmd = "save dontTerminateEdit=0 dontSaveIfUnmodified=0";
                fakeSocketWriteQueue(self->_document._fakeClientFd, saveCmd.data(),
                                     saveCmd.size());
                return;
            }

            // The engine writes the chosen format whatever the extension says,
            // and a file named for another format, e.g. x.odt holding DOCX,
            // can't be opened again without the package repair prompt, which
            // the app has no way to show, and x.txt opens as text. The name
            // can't be corrected after the dialog, so the user picks again.
            // A dot that names no format, as in Q3.final, stays.
            const QString suffix = QFileInfo(cleanedPath).suffix();
            if (suffix.compare(format, Qt::CaseInsensitive) != 0 &&
                extensions.contains(suffix, Qt::CaseInsensitive))
            {
                refuse(QObject::tr("The name ends in .%1, but the document is saved as %2. "
                                   "Choose a name ending in .%3.")
                           .arg(suffix, filterName, format));
                return;
            }

            const std::string saveasCmd = "saveas url=" + destUri.toString() +
                                          " format=" + format.toStdString() + " options=";
            fakeSocketWriteQueue(self->_document._fakeClientFd, saveasCmd.c_str(),
                                 saveasCmd.size());
        });

    QObject::connect(dialog, &QDialog::rejected,
                     [self = QPointer<Bridge>(this)]()
                     {
                         if (self)
                             self->evalJS("if (window.app && window.app.map) "
                                          "window.app.map.fire('saveascancelled');");
                     });

    // save never happened, so clear the save-in-flight flag
    QObject::connect(dialog, &QFileDialog::rejected, this, [this] { finishSaveAs(false); });

    dialog->open();
}

QVariant Bridge::cool(const QString& messageStr)
{
    const std::string message = messageStr.toStdString();
    LOG_TRC_NOFILE("From JS: cool: " << COOLProtocol::getAbbreviatedMessage(message));

    const StringVector tokens = StringVector::tokenize(message);
    if (tokens.empty())
        return {};

    if (_isAllowedCommand && !_isAllowedCommand(tokens[0]))
    {
        LOG_WRN("refused a message from the page: "
                << COOLProtocol::getAbbreviatedMessage(message));
        return {};
    }

    if (tokens.equals(0, "HULLO"))
    {
        if (_localSessionEnded) {
            LOG_WRN(
                "HULLO for appDocId " << _document._appDocId << " after its local session ended");
            return {};
        }

        // A HULLO while the connection is still up comes from a reload of the page, which then
        // rejoins the document as after a renderer crash:
        if (_app2js.joinable()) {
            detachFromView();
        }
        if (_detached)
        {
            // The connection was released when the renderer died, and the appDocId
            // survived. A fresh socket carrying the same appDocId rejoins the document
            // already loaded under it.
            _document._fakeClientFd = fakeSocketSocket();
            _detached = false;
            LOG_INF("reattaching appDocId " << _document._appDocId << " on new client fd "
                                            << _document._fakeClientFd);
        }
        else if (_retryingLoad)
        {
            _document._fakeClientFd = fakeSocketSocket();
            _retryingLoad = false;
            LOG_INF("reconnecting appDocId " << _document._appDocId << " on new client fd "
                                             << _document._fakeClientFd);
        }

        // Skip for starter screen (no document connection needed)
        if (_document._fakeClientFd == -1) {
            LOG_TRC_NOFILE("Starter screen - skipping COOLWSD connection");
            return {};
        }

        // JS side fully initialised – open our fake WebSocket to COOLWSD
        assert(coolwsd_server_socket_fd != -1);
        LOG_INF("HULLO for appDocId " << _document._appDocId << ", connecting client fd "
                                      << _document._fakeClientFd << " to server fd "
                                      << coolwsd_server_socket_fd);
        int rc = fakeSocketConnect(_document._fakeClientFd, coolwsd_server_socket_fd);
        if (rc == -1)
        {
            LOG_ERR("HULLO: failed to connect fakesocket");
            return {};
        }

        createAndStartMessagePumpThread();

        // 1st request: the initial GET /?file_path=...  (mimic WebSocket upgrade)
        std::string initMsg(_document._fileURL.toString() +
                            (" " + std::to_string(_document._appDocId)));
        // A document opened through the document portal is read under a path of the portal. Its
        // real location is the third token, so the relative links of the document, the chapters
        // of a master document for example, are relative to that.
        if (_document._fileURL.getScheme() == "file")
        {
            const std::string hostUri = coda::hostDisplayUriForPath(
                QString::fromStdString(_document._fileURL.getPath()));
            if (!hostUri.empty() && hostUri != _document._fileURL.toString())
                initMsg += ' ' + hostUri;
        }
        LOG_INF("sending handshake on client fd " << _document._fakeClientFd << ": " << initMsg);
        fakeSocketWriteQueue(_document._fakeClientFd, initMsg.c_str(), initMsg.size());
    }
    else if (tokens.equals(0, "loaddocument"))
    {
        // loaddocument url=file:///path/to/file.odt
        std::string newFileUrl;
        if (!COOLProtocol::getTokenString(tokens, "url", newFileUrl))
        {
            LOG_ERR("loaddocument: no url= specified");
            finishSaveAs(false);
            return {};
        }

        LOG_TRC_NOFILE("loaddocument: switching to URL: " << newFileUrl);

        if (_owner && _owner->isDraft())
            _owner->discardDraft();

        // A different document gets its own retry budget for the case where it
        // too is still unloading from an earlier use.
        _docUnloadingRetries = 0;

        // Close the existing fakesocket
        if (_document._fakeClientFd != -1) {
            fakeSocketClose(_document._fakeClientFd);
            _document._fakeClientFd = -1;
        }
        // Close the existing forwarding thread
        if (_app2js.joinable()) {
            fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
            _app2js.join();
        }

        // Create a new fakesocket
        _document._fakeClientFd = fakeSocketSocket();
        // Generate a new appDocId. The earlier document has ended, and its entry with it.
        if (!_secondaryView)
            ::DocumentData::deallocate(_document._appDocId);
        _document._appDocId = coda::generateNewAppDocId();
        coda::unregisterBridge(this);
        coda::registerBridge(_document._appDocId, this);
        // Update the file URL
        _document._fileURL = Poco::URI(newFileUrl);
        WebView::recoveredDocumentClosed();

        LOG_TRC_NOFILE("loaddocument: created new appDocId=" << _document._appDocId);

        // Connect to COOLWSD
        int rc = fakeSocketConnect(_document._fakeClientFd, coolwsd_server_socket_fd);
        if (rc == -1) {
            LOG_ERR("loaddocument: failed to connect fakesocket");
            finishSaveAs(false);
            return {};
        }

        createAndStartMessagePumpThread();

        // Send the initial message with the new file URL and appDocId
        std::string initialMessage(_document._fileURL.toString() +
                                   (" " + std::to_string(_document._appDocId)));
        fakeSocketWriteQueue(_document._fakeClientFd, initialMessage.c_str(), initialMessage.size());

        // Update window/tab title with new filename
        Poco::Path uriPath(_document._fileURL.getPath());
        QString fileName = QString::fromStdString(uriPath.getFileName());
        if (_owner)
            _owner->updateTitle(fileName);

        // Add the new document location to recent files.
        // For flatpak use the host location
        const std::string hostDisplayUri = coda::hostDisplayUriForPath(
            QString::fromStdString(_document._fileURL.getPath()));
        Application::getRecentFiles().add(_document._fileURL.toString(), hostDisplayUri);
        Application::addToDesktopRecentFiles(QString::fromStdString(_document._fileURL.getPath()));

        finishSaveAs(true);

        LOG_TRC_NOFILE("loaddocument: sent initial message with new appDocId");
        return {};
    }
    else if (tokens.equals(0, "WELCOME"))
    {
        // "WELCOME auto" is the first start or an update, "WELCOME" is Help > Latest Updates.
#if ENABLE_DEBUG
        // A debug build opens the slideshow only from the menu.
        const bool welcomeEnabled = !(tokens.size() > 1 && tokens.equals(1, "auto"));
#else
        const bool welcomeEnabled = true;
#endif
        const std::string welcomePath = getWelcomeSlideshowPath();
        struct stat st;
        if (!welcomeEnabled)
        {
            LOG_TRC_NOFILE("A debug build does not start the welcome slideshow by itself");
        }
        else if (FileUtil::getStatOfFile(welcomePath, st) == 0)
        {
            Poco::URI fileURL{Poco::Path(welcomePath)};
            QPointer<QMainWindow> parent = _owner ? _owner->mainWindow() : nullptr;
            QTimer::singleShot(0, [fileURL, parent]() {
                // A welcome slideshow that is open already comes to the front instead of a
                // second one.
                if (WebView* open = WebView::findOpenDocument(fileURL))
                {
                    open->activateWindow();
                    return;
                }
                WebView* wv = new WebView(Application::getProfile(), /*isWelcome*/ true);
                StandaloneWindow::wrap(wv, parent);
                wv->load(fileURL);
            });
            LOG_TRC_NOFILE("Opening welcome slideshow: " << welcomePath);
        }
        else
        {
            LOG_TRC_NOFILE("Welcome slideshow not found at: " << welcomePath);
        }
    }
    else if (tokens.equals(0, "WELCOMEVIEW"))
    {
        // "WELCOMEVIEW show <left> <top> <width> <height>" gives a part of the page in CSS
        // pixels. "WELCOMEVIEW hide" keeps the slideshow loaded and "WELCOMEVIEW close" ends it.
        // "WELCOMEVIEW preload <width> <height>" loads the slideshow at that size and shows
        // it nowhere yet. Each one runs on a later turn of the event loop, in the order they
        // came.
        QPointer<WebView> owner = _owner;
        const bool preload = tokens.equals(1, "preload");
        const std::size_t first = preload ? 2 : 4;
        if ((tokens.equals(1, "show") || preload) && tokens.size() >= first + 2)
        {
            try
            {
                // The numbers have a decimal point in every locale.
                const auto number = [&tokens](std::size_t index)
                {
                    bool ok = false;
                    const double value =
                        QLocale::c().toDouble(QString::fromStdString(tokens[index]), &ok);
                    if (!ok)
                        throw std::invalid_argument(tokens[index]);
                    return value;
                };
                const QRectF pageRect(preload ? 0 : number(2), preload ? 0 : number(3),
                                      number(first), number(first + 1));
                QTimer::singleShot(0, [owner, pageRect, preload]() {
                    if (owner)
                        owner->showEmbeddedWelcome(pageRect, !preload);
                });
            }
            catch (const std::exception&)
            {
                LOG_ERR("WELCOMEVIEW: invalid rectangle '" << tokens.substrFromToken(2) << "'");
            }
        }
        else if (tokens.equals(1, "hide"))
        {
            QTimer::singleShot(0, [owner]() {
                if (owner)
                    owner->hideEmbeddedWelcome();
            });
        }
        else if (tokens.equals(1, "close"))
        {
            QTimer::singleShot(0, [owner]() {
                if (owner)
                    owner->closeEmbeddedWelcome();
            });
        }
    }
    else if (tokens.equals(0, "EMBEDDEDREADY"))
    {
        if (_owner)
            _owner->embeddedReady();
    }
    else if (tokens.equals(0, "LICENSE"))
    {
        std::string licensePath = LO_PATH "/LICENSE.html";
        // Inside a snap, LO_PATH is a bind-mount that exists only in the
        // snap's mount namespace. xdg-desktop-portal hands the URL to the
        // host browser, which can't resolve that path — translate to the
        // host-visible $SNAP-rooted location.
        if (const char* snapRoot = std::getenv("SNAP"))
        {
            licensePath = std::string(snapRoot) + licensePath;
        }
        struct stat st;
        if (FileUtil::getStatOfFile(licensePath, st) == 0)
        {
            const QUrl url = QUrl::fromLocalFile(QString::fromStdString(licensePath));
            QDesktopServices::openUrl(url);
            LOG_TRC_NOFILE("Opening LICENSE.html: " << licensePath);
        }
        else
        {
            LOG_TRC_NOFILE("LICENSE.html not found at: " << licensePath);
        }
    }
    else if (tokens.equals(0, "COMMANDSTATECHANGED"))
    {
        Poco::JSON::Object::Ptr object;
        if (!JsonUtil::parseJSON(tokens.substrFromToken(1), object))
            return {};

        const std::string commandName = object->get("commandName").toString();
        if (commandName != ".uno:ModifiedStatus")
            return {};

        const bool wasModified = _modified;
        _modified = (object->get("state").toString() == "true");
        LOG_TRC_NOFILE("Document modified status changed: " << (_modified ? "modified" : "unmodified"));
        if (wasModified != _modified)
        {
            if (WebView* owner = _owner.data())
            {
                owner->onDocumentModifiedStatusChanged(_modified);
                if (wasModified && !_modified)
                    owner->onDocumentUnmodified();
            }
        }
    }
    else if (tokens.equals(0, "UPLOADSETTINGS"))
    {
        uploadAndApplySettings(tokens.substrFromToken(1));
        return {};
    }
    else if (tokens.equals(0, "FETCHSETTINGSFILE"))
    {
        auto result = Desktop::fetchSettingsFile(tokens.substrFromToken(1));
        if (result.content.empty())
            return {};

        // A QJsonObject holds no standard-library container, so its layout is the same in this
        // code and in the system Qt that turns the reply into JSON for the page.
        QJsonObject resultObject;
        resultObject["fileName"] = QString::fromStdString(result.fileName);
        resultObject["mimeType"] = QString::fromStdString(result.mimeType);
        resultObject["content"] = QString::fromStdString(result.content);

        return resultObject;
    }
    else if (tokens.equals(0, "FETCHSETTINGSCONFIG"))
    {
        return QString::fromStdString(Desktop::fetchSettingsConfig());
    }
    else if (tokens.equals(0, "SYNCSETTINGS"))
    {
        // The page of a remote document gets no secrets (it is in the remote server's origin):
        Desktop::syncSettings([this](const std::vector<char>& data) {
            send2JS(data);
        }, !_document._remoteInfo);
        return {};
    }
    else if (tokens.equals(0, "SETTINGSCLOSED"))
    {
        if (_onSettingsClosed)
        {
            const bool hasAIChange =
                tokens.equals(2, "aiconfigured") || tokens.equals(2, "aikeymissing");
            _onSettingsClosed(tokens.equals(1, "saved"), hasAIChange ? tokens[2] : std::string());
        }
        return {};
    }
    else if (tokens.equals(0, "VERSIONSTORESTATUS"))
    {
        return QString::fromStdString(versioning::statusJson());
    }
    else if (tokens.equals(0, "SETVERSIONSTORELIMITS"))
    {
        versioning::applyLimitsJson(tokens.substrFromToken(1), Application::getPrefs());
        return {};
    }
    else if (tokens.equals(0, "CLEARALLVERSIONS"))
    {
        return QString::fromStdString(versioning::clearAllJson());
    }
    else if (tokens.equals(0, "SETDARKMODE"))
    {
        const bool dark = tokens.equals(1, "true");
        Desktop::setDarkMode(dark);
        // The tab strips follow the saved dark mode choice.
        const QString theme = dark ? QStringLiteral("dark") : QStringLiteral("light");
        for (TabbedWindow* tw : TabbedWindow::allWindows())
            tw->manager()->applyTheme(theme);
        return {};
    }
    else if (tokens.equals(0, "OPENSECONDARYVIEW"))
    {
        if (WebView* owner = _owner.data())
            owner->openSecondaryView();
        return {};
    }
    else if (tokens.equals(0, "SETUIZOOM"))
    {
        int percent = 0;
        try
        {
            percent = std::stoi(tokens[1]);
        }
        catch (const std::exception&)
        {
            LOG_ERR("SETUIZOOM: invalid zoom percentage '" << tokens[1] << "'");
            return {};
        }
        Desktop::setUIZoomPercent(percent);
        // The zoom is a per-application preference, so every open window
        // follows the new value at once.
        WebView::applyUIZoomToAll();
        return {};
    }
    else if (tokens.equals(0, "GETUIZOOM"))
    {
        return Desktop::getUIZoomPercent();
    }
    else if (tokens.equals(0, "GETVERSIONINFO"))
    {
        return QString::fromStdString(Util::getVersionJSON(EnableExperimental));
    }
    else if (tokens.equals(0, "TABTHUMBNAIL"))
    {
        if (WebView* owner = _owner.data())
            owner->updateThumbnail(tokens.substrFromToken(1));
        return {};
    }
    else if (tokens.equals(0, "FETCHAIMODELS"))
    {
        return QString::fromStdString(Desktop::fetchAIModels(tokens.substrFromToken(1)));
    }
    else if (tokens.equals(0, "GETGLOBALCOMMANDVALUES"))
    {
        // The engine answers once it has initialised, and under its own lock, which its thread can
        // hold while it waits for this thread. So a thread of its own asks, and this thread runs
        // its events until the answer is there.
        std::string values;
        QEventLoop loop;
        std::thread asker(
            [&values, &loop, command = tokens.substrFromToken(1)]
            {
                values = getGlobalCommandValues(command);
                QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
            });
        loop.exec();
        asker.join();
        return QString::fromStdString(values);
    }
    else if (tokens.equals(0, "SAVESTARTED"))
    {
        // JS-side hand-off raised from the save() entry-point in
        // browser/src/control/Toolbar.js as the 'save' WS message
        // goes out.  The JS-side SAVECOMPLETED below closes out via
        // finishSave().
        _saveInFlight = true;
        LOG_TRC_NOFILE("Bridge::cool SAVESTARTED: _saveInFlight=true");
    }
    else if (tokens.equals(0, "BYE") || tokens.equals(0, "EXIT_TEST"))
    {
        const bool quitApp = tokens.equals(0, "EXIT_TEST");
        LOG_INF((quitApp ? "EXIT_TEST" : "BYE")
                << " -- closing document with appDocId " << _document._appDocId
                << (quitApp ? " and quitting" : ""));
        // Render the shared clipboard's lazy transferable into engine-held
        // bytes before destroying the document, so a paste after the
        // document closes still works. The document stays open after a
        // secondary view of it closes.
        if (!_secondaryView)
            flushClipboardOnDocClose(_document._appDocId);

        if (_document._remoteInfo) {
            _localSessionEnded = true;
        }
        fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
        // The page-JS is already terminating, so the close below must not
        // drive another save-if-dirty round-trip through it.
        _readyToClose = true;
        QPointer<WebView> owner = _owner;
        QTimer::singleShot(0, [owner, quitApp]() {
            if (owner)
                owner->requestClose();
            if (quitApp)
                QApplication::quit();
        });
    }
    else if (tokens.equals(0, "REMOTEBOOTSTRAPFAILED"))
    {
        const QString server = _document._remoteInfo ? _document._remoteInfo->coolServer : QString();
        QString serverName = QObject::tr("the Collabora Office for Web server");
        if (!server.isEmpty())
            serverName = server;

        const std::string error = tokens.substrFromToken(1);
        const std::string title = QObject::tr("Cannot open remote document").toStdString();
        const std::vector<std::string> paragraphs {
            "Could not open the document from " + serverName.toStdString() + ".",
            "Details: " + error
        };

        // In an editor frame the integrator's page stays, and only the frame shows the failure.
        if (_frame)
        {
            LOG_ERR("remote bootstrap failed in the editor frame: " << error);
            evalJS(FailurePage::script(title, paragraphs));
            return {};
        }

        const QString html = QString::fromStdString(FailurePage::html(title, paragraphs));
        QTimer::singleShot(0, [this, html]() {
            if (_webView) {
                _webView->setHtml(html);
            }
            markReadyToClose();
        });
    }
    else if (tokens.equals(0, "TEXTCLIPBOARD"))
    {
        QString text = QString::fromStdString(tokens.substrFromToken(1));
        // The dataChanged watcher (QtClipboard.cpp) records the ownership
        // loss, so the next in-document paste reads this plain text through
        // the clipboard provider instead of replaying the stale engine copy.
        QApplication::clipboard()->setText(text);
    }
    else if (tokens.equals(0, "GETRECENTDOCS"))
    {
        // The list leaves out the documents that are open, and the welcome slideshow.
        std::set<std::string> leaveOut = WebView::openDocumentURIs();
        leaveOut.insert(Poco::URI(Poco::Path(getWelcomeSlideshowPath())).toString());
        QString result =
            QString::fromStdString(Application::getRecentFiles().serialiseFiltered(leaveOut));
        LOG_TRC_NOFILE("GETRECENTDOCS: returning recent documents");
        return result;
    }
    else if (tokens.equals(0, "GETUSERTEMPLATES"))
    {
        QJsonArray result;
        for (const UserTemplates::Entry& entry : Application::getUserTemplates().list())
            result.append(userTemplateToJson(entry));
        return result;
    }
    else if (tokens.equals(0, "GETACCOUNTTEMPLATES"))
    {
        QJsonArray result;
        for (const QString& accountId : Application::accountIdsWithPresets())
        {
            QJsonArray templates;
            for (const UserTemplates::Entry& entry :
                 Application::getAccountPresets(accountId)->templates())
                templates.append(userTemplateToJson(entry));
            if (templates.isEmpty())
                continue;

            QJsonObject account;
            account["account"] = accountId;
            account["templates"] = templates;
            result.append(account);
        }
        return result;
    }
    else if (tokens.equals(0, "GETACCOUNTCLOUDPROVIDERS"))
    {
        QJsonArray result;
        for (const QString& accountId : Application::accountIdsWithPresets())
        {
            std::optional<std::string> text =
                Application::getAccountPresets(accountId)->providerFileText();
            if (!text)
                continue;

            QJsonObject entry;
            entry["account"] = accountId;
            entry["text"] = QString::fromStdString(*text);
            result.append(entry);
        }
        return result;
    }
    else if (tokens.equals(0, "PICKUSERTEMPLATE"))
    {
        QStringList patterns;
        for (const std::string& extension : UserTemplates::acceptedExtensions())
            patterns << QStringLiteral("*.") + QString::fromStdString(extension);

        QFileDialog dialog(_webView, QObject::tr("Add Template"), QString(),
                           caseInsensitiveNameFilter(QObject::tr("Templates and documents") + " (" +
                                                     patterns.join(' ') + ")"));
        dialog.setOption(QFileDialog::HideNameFilterDetails);
        dialog.setFileMode(QFileDialog::ExistingFile);
        if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
            return {};

        return CODAWebEngineView::templateFileToJson(dialog.selectedFiles().first());
    }
    else if (tokens.equals(0, "SETTEMPLATEDROPTARGET"))
    {
        // e.g. "SETTEMPLATEDROPTARGET on" while the page shows a drop zone for template files
        if (auto* coda = dynamic_cast<CODAWebEngineView*>(_webView))
            coda->setTemplateDropTarget(tokens.equals(1, "on"));
    }
    else if (tokens.equals(0, "ADDUSERTEMPLATE"))
    {
        // e.g. "ADDUSERTEMPLATE name=Invoice source=%2Fhome%2F...%2FInvoice.ott"
        std::string name, source;
        COOLProtocol::getTokenString(tokens, "name", name);
        COOLProtocol::getTokenString(tokens, "source", source);
        const std::optional<UserTemplates::Entry> entry =
            Application::getUserTemplates().addFile(percentDecoded(source), percentDecoded(name));
        if (!entry)
            return {};
        return userTemplateToJson(*entry);
    }
    else if (tokens.equals(0, "RENAMEUSERTEMPLATE"))
    {
        std::string id, name;
        COOLProtocol::getTokenString(tokens, "id", id);
        COOLProtocol::getTokenString(tokens, "name", name);
        const std::optional<UserTemplates::Entry> entry =
            Application::getUserTemplates().rename(id, percentDecoded(name));
        if (!entry)
            return {};
        return userTemplateToJson(*entry);
    }
    else if (tokens.equals(0, "REMOVEUSERTEMPLATE"))
    {
        std::string id;
        COOLProtocol::getTokenString(tokens, "id", id);
        if (!Application::getUserTemplates().remove(id))
            return {};
        return true;
    }
    else if (tokens.equals(0, "openremote"))
    {
        // The server URL comes with the message, from the backstage's
        // cloud-provider tile, so no URL prompt is needed.
        if (tokens.size() < 2)
        {
            LOG_WRN("openremote: missing server URL");
            return {};
        }
        QString serverUrl = QString::fromStdString(
            std::string(tokens[1]));
        std::string accountId;
        COOLProtocol::getTokenString(tokens, "account", accountId);
        // A request that names no account signs in on the profile every window shares.
        QWebEngineProfile* pickerProfile =
            accountId.empty() ? Application::getProfile()
                              : Application::getAccountProfile(QString::fromStdString(accountId));
        LOG_DBG("openremote: account '" << accountId << "' opens on the "
                << (pickerProfile == Application::getProfile() ? "shared" : "account's")
                << " profile");
        auto* webView = _webView;
        const QString account = QString::fromStdString(accountId);
        QTimer::singleShot(0, [serverUrl, webView, pickerProfile, account]() {
            coda::openRemoteFile(serverUrl, webView, Application::getProfile(), pickerProfile,
                                 account);
        });
    }
    else if (tokens.equals(0, "removecloudaccount"))
    {
        std::string accountId;
        COOLProtocol::getTokenString(tokens, "account", accountId);
        const QString account = QString::fromStdString(accountId);

        // Documents opened from this account use its profile to stay signed in.
        if (!coda::closeAccountWindows(account))
        {
            LOG_WRN("removecloudaccount: refused, the account still has open documents");
            return QStringLiteral("refused");
        }

        Application::deleteAccountProfile(account);
    }
    else if (tokens.equals(0, "CLEARACCOUNTPRESETS"))
    {
        std::string accountId;
        COOLProtocol::getTokenString(tokens, "account", accountId);
        const QString account = QString::fromStdString(accountId);

        // An open window of the account keeps storing the files of the server it shows.
        if (Application::countAccountProfileViews(account) > 0)
        {
            LOG_WRN("CLEARACCOUNTPRESETS: refused, the account still has open documents");
            return QStringLiteral("refused");
        }

        if (std::optional<AccountPresets> presets = Application::getAccountPresets(account))
            presets->removeAll();
    }
    else if (message == "uno .uno:Open")
    {
        QStringList nameFilters;
        for (const QString& filter :
             QObject::tr("All Files (*);;"
                         "Text Documents (*.odt *.ott *.doc *.docx *.rtf *.txt);;"
                         "Spreadsheets (*.ods *.ots *.xls *.xlsx *.csv);;"
                         "Presentations (*.odp *.otp *.ppt *.pptx);;"
                         "PDF Documents (*.pdf)")
                 .split(QStringLiteral(";;")))
            nameFilters << caseInsensitiveNameFilter(filter);

        QFileDialog* dialog = new QFileDialog(_webView, QObject::tr("Open File"));
        dialog->setNameFilters(nameFilters);
        dialog->setOption(QFileDialog::HideNameFilterDetails);
        dialog->setFileMode(QFileDialog::ExistingFiles);
        dialog->setAttribute(Qt::WA_DeleteOnClose);

        QObject::connect(dialog, &QFileDialog::filesSelected,
                         [this](const QStringList& filePaths)
                         {
                             // Under flatpak the picker returns sandboxed document-portal paths,
                             // resolve the real host location for the recent-files list.
                             QStringList displayUris;
                             displayUris.reserve(filePaths.size());
                             for (const QString& filePath : filePaths)
                                 displayUris << QString::fromStdString(
                                     coda::hostDisplayUriForPath(filePath));

                             openInPlaceOfStarter(_owner,
                                                  [&]()
                                                  {
                                                      // openInPlaceOfStarter calls this only before
                                                      // it returns [-coplugin:capture]:
                                                      coda::openFiles(filePaths, displayUris);
                                                      return true;
                                                  });

                             // The picked document opens in its own window; return the
                             // originating window to its document view.
                             evalJS("window.app?.map?.backstageView?.returnToDocumentView();");
                         });

        dialog->open();
    }
    else if (message == "uno .uno:NewDoc" || message == "uno .uno:NewDocText" ||
             message == "uno .uno:NewDocSpreadsheet" ||
             message == "uno .uno:NewDocPresentation" || message == "uno .uno:NewDocDraw")
    {
        const char* docType = "writer";
        if (message == "uno .uno:NewDocSpreadsheet") docType = "calc";
        else if (message == "uno .uno:NewDocPresentation") docType = "impress";
        else if (message == "uno .uno:NewDocDraw") docType = "draw";

        openInPlaceOfStarter(_owner, [&]() { return coda::openNewDocument(docType, {}, {}); });
    }
    else if (tokens.equals(0, "uno") && tokens.equals(1, ".uno:SaveAs"))
    {
        assert(_document._fakeClientFd != -1);

        // The format is chosen on the backstage Save As view before the file
        // dialog opens: the card sends its format and label, the format the
        // document is loaded in, and the extensions the engine has filters
        // for. A Save As without a format is sent to that view.
        std::string format;
        if (COOLProtocol::getTokenString(tokens, "format", format))
        {
            std::string labelToken;
            std::string label;
            if (COOLProtocol::getTokenString(tokens, "label", labelToken))
                Poco::URI::decode(labelToken, label);
            std::string currentFormat;
            COOLProtocol::getTokenString(tokens, "currentformat", currentFormat);
            std::string extensions;
            COOLProtocol::getTokenString(tokens, "extensions", extensions);
            saveDocumentAs(QString::fromStdString(format), QString::fromStdString(label),
                           QString::fromStdString(currentFormat),
                           QString::fromStdString(extensions).split(',', Qt::SkipEmptyParts));
        }
        else
            showSaveAsView();
    }
    else if (message == "uno .uno:CloseWin")
    {
        // Defer: requestClose() may delete this WebView and Bridge, and we are
        // still running inside the bridge here.
        QPointer<WebView> owner = _owner;
        QTimer::singleShot(0, [owner]() {
            if (owner)
                owner->requestClose();
        });
    }
    else if (message == "uno .uno:NextDocumentTab" ||
             message == "uno .uno:PreviousDocumentTab" ||
             message == "uno .uno:RecentlyUsedDocumentTab")
    {
        const bool recentlyUsed = (message == "uno .uno:RecentlyUsedDocumentTab");
        const int delta = (message == "uno .uno:PreviousDocumentTab") ? -1 : 1;
        // Defer, as CloseWin does: the tab switch runs from the event loop.
        QPointer<WebView> owner = _owner;
        QTimer::singleShot(0, [owner, recentlyUsed, delta]() {
            if (!owner)
                return;
            if (auto* tw = qobject_cast<TabbedWindow*>(owner->mainWindow()))
            {
                if (recentlyUsed)
                    tw->manager()->activateRecentlyUsedTab();
                else
                    tw->manager()->activateAdjacentTab(delta);
            }
        });
    }
    else if (message == "uno .uno:Quit")
    {
        // The application exits when the last window has gone. The close runs from the event
        // loop, so that the page-JS call this arrives on has returned before the web view it
        // came from is destroyed.
        QTimer::singleShot(0, []() { closeEveryWindow(); });
    }
    else if (tokens.equals(0, "EXCHANGEMONITORS"))
    {
        if (auto* coda = dynamic_cast<CODAWebEngineView*>(_webView))
            coda->exchangeMonitors();
    }
    else if (tokens.equals(0, "exportfile"))
    {
        // Used by both .uno:SaveGraphic (Save Image) and .uno:ExportToPDF
        // (PDF with options) — take the suggested filename from the source URL
        // so the dialog title and default name match what was actually written.
        std::string fileUrl;
        if (!COOLProtocol::getTokenString(tokens, "url", fileUrl))
        {
            LOG_ERR("exportfile: no url= specified");
            return {};
        }

        const QUrl srcUrl(QString::fromStdString(fileUrl));
        const QString srcPath = srcUrl.toLocalFile();
        if (srcPath.isEmpty() || !QFileInfo::exists(srcPath))
        {
            LOG_ERR("exportfile: source file not found: " << fileUrl);
            return {};
        }

        const QFileInfo srcInfo(srcPath);
        QString suggestedName = srcInfo.fileName();
        if (suggestedName.isEmpty())
        {
            const QString ext = srcInfo.suffix();
            suggestedName = QStringLiteral("export.") + (ext.isEmpty() ? QStringLiteral("bin") : ext);
        }

        showSaveFileDialog(_webView, QObject::tr("Save File"), suggestedName,
                           srcPath.toStdString(),
                           [srcPath](bool ok)
                           {
                               // The source stays behind on failure for another attempt.
                               if (ok)
                                   QFile::remove(srcPath);
                           });
    }
    else if (tokens.equals(0, "extensionsavefile"))
    {
        // A JS extension (see browser Control.Extension.ts) generated a file -
        // e.g. LibreLogo's PICTURE "x.svg" export - and asked to save it. The
        // bytes travel base64 in the message; write them to a temp file and
        // reuse the same save dialog as exportfile.
        std::string name, data;
        COOLProtocol::getTokenString(tokens, "name", name);
        if (!COOLProtocol::getTokenString(tokens, "data", data))
        {
            LOG_ERR("extensionsavefile: no data= specified");
            return {};
        }
        QString suggestedName = QUrl::fromPercentEncoding(QByteArray::fromStdString(name));
        suggestedName = QFileInfo(suggestedName).fileName();
        if (suggestedName.isEmpty())
            suggestedName = QStringLiteral("file");
        const QByteArray bytes = QByteArray::fromBase64(QByteArray::fromStdString(data));

        QString tmpPath = QDir(QDir::tempPath()).filePath(suggestedName);
        QFile tmp(tmpPath);
        if (!tmp.open(QIODevice::WriteOnly) || tmp.write(bytes) != bytes.size())
        {
            LOG_ERR("extensionsavefile: could not write temp file: " << tmpPath.toStdString());
            return {};
        }
        tmp.close();

        showSaveFileDialog(_webView, QObject::tr("Save File"), suggestedName,
                           tmpPath.toStdString(),
                           [tmpPath](bool /*ok*/)
                           {
                               // The dialog copies to the chosen path; drop the temp either way.
                               QFile::remove(tmpPath);
                           });
    }
    else if (tokens.equals(0, "GRANTLINKEDFILES"))
    {
        // The document links to files the app may not read: in a sandbox, files outside the
        // folders the app reads. Each is read from a folder the user chose, under the path the
        // app reads it under; their links are then updated, which choosing the folder agrees to.
        const QJsonDocument json = QJsonDocument::fromJson(
            QByteArray::fromStdString(message.substr(std::string("GRANTLINKEDFILES ").size())));
        QStringList hostPaths;
        QStringList ids;
        for (const QJsonValue& link : json.object()["links"].toArray())
        {
            const QUrl url(link.toObject()["url"].toString());
            if (url.isLocalFile())
            {
                hostPaths << url.toLocalFile();
                ids << link.toObject()["id"].toString();
            }
        }
        if (hostPaths.isEmpty())
            return {};

        const std::function<void()> giveFiles = [this, hostPaths, ids]()
        {
            for (int i = 0; i < hostPaths.size(); ++i)
            {
                const QString readable = readablePathFor(hostPaths[i]);
                if (readable.isEmpty() || readable == hostPaths[i])
                    continue;
                const std::string source =
                    "linkedfile source id=" + Uri::encode(ids[i].toStdString()) + " file=" +
                    Uri::encode(QUrl::fromLocalFile(readable).toString().toStdString());
                fakeSocketWriteQueue(_document._fakeClientFd, source.c_str(), source.size());
            }
            const std::string allow = "allowlinkupdate";
            fakeSocketWriteQueue(_document._fakeClientFd, allow.c_str(), allow.size());
        };

        // A folder chosen before may hold them all.
        bool allKnown = true;
        for (const QString& hostPath : hostPaths)
            allKnown = allKnown && (QFileInfo(hostPath).isReadable() || !readablePathFor(hostPath).isEmpty());
        if (allKnown)
        {
            giveFiles();
            return {};
        }

        const QString folder = QFileDialog::getExistingDirectory(
            _webView, QObject::tr("Choose the folder that holds the files this document links to"),
            commonFolder(hostPaths));
        if (folder.isEmpty())
            return {};
        rememberLinkedFolder(folder);
        giveFiles();
    }
    else if (tokens.equals(0, "HYPERLINK"))
        openHyperlink(tokens.substrFromToken(1));
    else if (tokens.equals(0, "opendoc"))
    {
        // e.g. "opendoc file=file%3A%2F%2F%2Fhome%2F...something.odt draft=true"
        std::string fileArg;
        if (!COOLProtocol::getTokenString(tokens, "file", fileArg))
        {
            LOG_ERR("opendoc: no file= specified");
            return {};
        }
        QString decodedUri = QUrl::fromPercentEncoding(QByteArray::fromStdString(fileArg));

        QUrl url(decodedUri);
        const QString localPath =
            readableLocalPath(url.isLocalFile() ? url.toLocalFile() : decodedUri);

        QFileInfo fileInfo(localPath);
        if (!fileInfo.exists() || !fileInfo.isFile())
        {
            LOG_ERR("opendoc: file does not exist: " << localPath.toStdString());
            return {};
        }

        QString absolutePath = fileInfo.absoluteFilePath();

        // A draft closed unsaved is deleted, so only files in the drafts folder open as drafts.
        std::string draftArg;
        if (COOLProtocol::getTokenString(tokens, "draft", draftArg) && draftArg == "true")
        {
            if (drafts::contains(absolutePath.toStdString()))
            {
                openInPlaceOfStarter(_owner,
                                     [&]()
                                     {
                                         coda::openDraftCopy(absolutePath);
                                         return true;
                                     });
                LOG_INF("opendoc: opened draft: " << absolutePath.toStdString());
                return {};
            }
            LOG_WRN("opendoc: not opening a file outside the drafts folder as a draft: "
                    << absolutePath.toStdString());
        }

        const QStringList displayUri{ QString::fromStdString(
            coda::hostDisplayUriForPath(absolutePath)) };
        openInPlaceOfStarter(_owner,
                             [&]()
                             {
                                 coda::openFiles(QStringList() << absolutePath, displayUri);
                                 return true;
                             });

        LOG_INF("opendoc: opened file: " << absolutePath.toStdString());
        return {};
    }
    else if (tokens.equals(0, "newdoc"))
    {
        // e.g."newdoc type=writer template=%2Fhome%2F...something.ott basename=Cool%20Text%20CV"
        std::string typeToken, templateToken, basenameToken;
        if (!COOLProtocol::getTokenString(tokens, "type", typeToken))
        {
            LOG_ERR("No type parameter in message '" << message << "'");
            return {};
        }

        // template is optional
        COOLProtocol::getTokenString(tokens, "template", templateToken);

        // basename is optional, when provided overrides the default file
        // names like "Text Document (1).odt" to "basename (1).odt"
        COOLProtocol::getTokenString(tokens, "basename", basenameToken);

        std::string templatePath;
        if (!templateToken.empty())
        {
            templatePath =
                QUrl::fromPercentEncoding(QByteArray::fromStdString(templateToken)).toStdString();
        }

        std::string decodedBasename;
        Poco::URI::decode(basenameToken, decodedBasename);

        openInPlaceOfStarter(
            _owner,
            [&]() { return coda::openNewDocument(typeToken, templatePath, decodedBasename); });
    }
    else if (tokens.equals(0, "switchToServerMode"))
    {
        // Tear down the local-LOKit side of a remote document, whose page then asks for the
        // server's own editor in its editor frame (the page-JS also sends {"type":"bye"} on its
        // collab WS before triggering this, and here we only handle the FakeSocket teardown):
        if (!_document._remoteInfo)
            return {};

        _localSessionEnded = true;

        // Stop the local FakeSocket message pump.  The in-process kit
        // will exit on its own once its socket is gone.
        if (_closeNotificationPipeForForwardingThread[0] >= 0)
        {
            fakeSocketClose(_closeNotificationPipeForForwardingThread[0]);
            _closeNotificationPipeForForwardingThread[0] = -1;
        }

        // By now the page's JS has muted postMobileMessage, so a subsequent closeEvent has
        // no way to drive the JS-side _saveAndClose round-trip and would otherwise hang waiting for
        // a CLOSE_WINDOW that can never arrive; the COOL server session handles save-on-disconnect
        // like a plain-browser editor tab, so let teardown proceed straight away:
        _readyToClose = true;
    }
    else if (tokens.equals(0, "SAVECOMPLETED"))
    {
        // Page-JS finished the save (and, for remote docs, the
        // subsequent integrator upload via collab.uploadFile).
        // Clear _saveInFlight and release any close that has been
        // waiting on us.
        saveCompleted();
    }
    else if (tokens.equals(0, "RECOVEREDSAVED"))
    {
        // The page saved a recovered document to its own file, and keeps it open.
        WebView::recoveredDocumentClosed();
        saveCompleted();
        finishSaveAs(true);
    }
    else if (tokens.equals(0, "SAVEFAILED"))
    {
        finishSave(false);
        // The page is about to prompt, in a tab that may be hidden.
        if (tokens.equals(1, "prompt"))
            if (WebView* owner = _owner.data())
                owner->activateWindow();
    }
    else if (tokens.equals(0, "SAVEAS_AND_CLOSE"))
    {
        saveAsAndClose();
    }
    else if (tokens.equals(0, "DISCARD_DRAFT"))
    {
        if (_owner)
            _owner->discardDraft();
    }
    else if (tokens.equals(0, "BRING_TO_FRONT"))
    {
        // The page is about to prompt, in a tab that may be hidden.
        if (WebView* owner = _owner.data())
            owner->activateWindow();
    }
    else if (tokens.equals(0, "READONLYNOTICEDISMISSED"))
    {
        if (WebView* owner = _owner.data())
            owner->setReadOnlyNoticeDismissed();
    }
    else if (tokens.equals(0, "CLOSE_CANCELLED"))
    {
        if (WebView* owner = _owner.data())
            owner->closeCancelled();
    }
    else if (tokens.equals(0, "CLOSE_WINDOW"))
    {
        // Page-JS is done with the save-if-dirty step initiated by
        // saveAndClose() (the save finished, the doc was clean, or
        // the draft was discarded).  Trip _readyToClose so the
        // re-entry into TabManager::closeTab (or the standalone
        // window's closeEvent) proceeds with teardown instead of
        // looping back here.
        closeWhenReady();
    }
    else
    {
        // Forward arbitrary payload from JS -> Online
        fakeSocketWriteQueue(_document._fakeClientFd, message.c_str(), message.size());
    }
    return {};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
