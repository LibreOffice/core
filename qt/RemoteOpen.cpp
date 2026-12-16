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

#include <qt/RemoteOpen.hpp>
#include <COKit/COKit.hxx>
#include <common/CODAConfig.hpp>
#include <common/EditorFrameForm.hpp>
#include <common/EditorFrameMessages.hpp>
#include <common/EditorFrameScripts.hpp>
#include <common/FailurePage.hpp>
#include <common/Log.hpp>
#include <common/MobileApp.hpp>
#include <common/SettingsPageMessages.hpp>
#include <common/SettingsStorage.hpp>
#include <common/Uri.hpp>
#include <net/FakeSocket.hpp>
#include <qt/CoolLocalSchemeHandler.hpp>
#include <qt/WebView.hpp>
#include <qt/WindowUtils.hpp>
#include <qt/bridge.hpp>
#include <qt/qt.hpp>

#include <QApplication>
#include <QAuthenticator>
#include <QBuffer>
#include <QByteArray>
#include <QCloseEvent>
#include <QDeadlineTimer>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSize>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFrame>
#include <QWebEngineLoadingInfo>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineView>

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
/// In pixels.
const QSize ACCOUNT_WINDOW_SIZE(1280, 860);
const QSize SETTINGS_DIALOG_SIZE(800, 510);

/// Builds CODA's editor page in the emptied editor iframe. It loads CODA's page, scripts and
/// styles from coollocal:.
const char* PUT_CODA_PAGE_IN_SCRIPT = R"JS(
(config, clientDocumentLoadingRefusal) => {
    // The frame can leave the form's origin before this runs.
    // Page scripts cannot redefine location.
    if (location.origin !== config.formOrigin)
        return;

    if (window.codaRemotePage)
        return;

    window.codaRemotePage = {
        base: config.base,
        messageUrl: config.messageUrl,
        settings: config.settings,
        accessToken: config.accessToken,
        accessTokenTtl: config.accessTokenTtl,
    };

    const text = (response) => {
        if (!response.ok)
            throw new Error('a request returned ' + response.status);
        return response.text();
    };

    const appPage = fetch(config.base + 'cool-qt.html').then(text);

    const refusal = clientDocumentLoadingRefusal(config.formUrl);

    Promise.all([appPage, refusal]).then(([appHtml, reason]) => {
        // Without client document loading, native code learns why, and shows the server's own
        // editor in the frame:
        if (reason !== null) {
            fetch(config.messageUrl + '&kind=serverEditor&message=' + reason);
            return;
        }

        const app = new DOMParser().parseFromString(appHtml, 'text/html');
        const isRelative = (address) => address && !address.includes(':');

        for (const link of app.querySelectorAll('link[href]'))
            if (isRelative(link.getAttribute('href')))
                link.href = config.base + link.getAttribute('href');

        // Remove the scripts from the local cool-qt.html: moved scripts never run. We add them
        // again later as 'coollocal://bundled/<path>' so that they are loaded from CODA.
        const scripts = Array.from(app.scripts);
        scripts.forEach((script) => script.remove());
        const sources = scripts.map((script) => script.getAttribute('src')).filter(isRelative);

        // Replace the frame's empty <html>, left by EditorFrameScripts::emptyCoolPageScript, with
        // CODA's <html>.
        document.documentElement.replaceWith(document.adoptNode(app.documentElement));

        // The load event fired when the page was emptied, and CODA's start waits for it.
        const loaded = () => window.dispatchEvent(new Event('load'));

        // Add CODA's scripts again, from config.base (coollocal://bundled/). With async off,
        // they load in parallel and run in order.
        sources.forEach((source, index) => {
            const script = document.createElement('script');
            script.src = config.base + source;
            script.async = false;
            if (index === sources.length - 1)
                script.addEventListener('load', loaded);

            document.head.append(script);
        });
    }).catch((error) => console.error('CODA could not put its editor page in: ' + error.message));
}
)JS";

/// True while a window from window.open('') still has its empty about:blank document.
const char* BLANK_DOCUMENT_SCRIPT = R"JS(
location.href === 'about:blank'
    && document.documentElement.innerHTML === '<head></head><body></body>'
)JS";

/// The origin of a new window's document once a page commits there, or '' before that.
const char* COMMITTED_ORIGIN_SCRIPT = "location.protocol === 'about:' ? '' : self.origin";

const char* SETTINGS_BRIDGE_SCRIPT = R"JS(
(() => {
    window.ThisIsTheQtApp = true;

    // Stubs that queue the messages, as QWebChannel doesn't initialize immediately.
    const messageQueue = [];
    window.postMobileMessage = (msg) =>
        new Promise((resolve) => messageQueue.push({ msg, resolve }));
    window.postMobileCall = window.postMobileMessage;

    const connect = () => new QWebChannel(qt.webChannelTransport, (channel) => {
        const bridge = channel.objects.bridge;
        window.postMobileMessage = (msg) => bridge.cool(msg);
        window.postMobileCall = window.postMobileMessage;

        for (const { msg, resolve } of messageQueue)
            resolve(bridge.cool(msg));
        messageQueue.length = 0;
    });
    if (window.qt && qt.webChannelTransport)
        connect();
    else
        document.addEventListener('DOMContentLoaded', connect);
})();
)JS";

/// Where the editor frame loads CODA's files from.
const QString COOLLOCAL_BUNDLED_URL = QStringLiteral("coollocal://bundled/");

/// Where the editor frame posts its messages to native code.
const QString COOLLOCAL_MESSAGE_URL = QStringLiteral("coollocal://message/");

/// Starts the fragment that names an editor frame, as in "#coda=<id>".
const QString FRAME_ID_PREFIX = QStringLiteral("coda=");

/// How often to look for the emptied editor frame after a form was kept.
constexpr std::chrono::milliseconds EDITOR_CHECK_INTERVAL(50);

/// 200 checks are 10 seconds.
constexpr int EDITOR_CHECKS = 200;

/// How long each request that asks the account for its sign-in provider may take.
constexpr std::chrono::milliseconds PROVIDER_LOOKUP_TIMEOUT(10000);

/// How long all the lookups may take together, as the first page waits for them.
constexpr std::chrono::milliseconds PROVIDER_LOOKUP_DEADLINE(20000);

/// The largest reply taken. A discovery document is about 2 to 5 KB.
constexpr qint64 PROVIDER_REPLY_MAX_BYTES = 64 * 1024;

/// 2 MiB. The form Nextcloud posts for a document is about 5 KB.
constexpr qsizetype MAX_FORM_BYTES = 2 * 1024 * 1024;

/// The longest string V8 makes, in UTF-16 units: 2^29 - 24, measured in Qt WebEngine 6.11.
constexpr qsizetype MAX_JS_STRING_UNITS = 536'870'888;

/// A message from the frame is one JS string, and a UTF-16 unit is at most 3 bytes of UTF-8.
constexpr qsizetype MAX_MESSAGE_BYTES = 3 * MAX_JS_STRING_UNITS;

/// In pixels.
constexpr int LOGIN_BAR_WIDTH = 200;

/// How long a page's downloads are refused after the user cancels a save dialog.
constexpr std::chrono::seconds DOWNLOAD_PAUSE_AFTER_CANCEL(5);

/// How long a refused new window stays, hidden, before it closes.
constexpr std::chrono::seconds REFUSED_WINDOW_CLOSE_DELAY(5);

void answer(QWebEngineUrlRequestJob* job, const QByteArray& text)
{
    auto* buffer = new QBuffer(job);
    buffer->setData(text);
    job->reply("text/plain", buffer);
}

/// The page takes an empty answer as a file that is not there.
QByteArray readBundledFile(const QString& path)
{
    const QString filePath = coda::bundledFilePath(path);
    if (filePath.isEmpty())
        return QByteArray();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        LOG_WRN("account window: \"" << path.toStdString() << "\" not found in the coda bundle");
        return QByteArray();
    }

    return file.readAll();
}

void refuseClipboardRead(QWebEnginePermission const & permission) {
    if (permission.permissionType() == QWebEnginePermission::PermissionType::ClipboardReadWrite) {
        LOG_WRN("account window: refused: a page asked to read the clipboard");
        permission.deny();
    }
}

class CloudAccountPage;

/// The integrator opens a document by posting a form with the token and settings into the iframe
/// that holds the editor. This keeps a copy of that form. It redirects the request to the same
/// address with a new id as its fragment. coolwsd never sees the fragment, and the frame keeps it.
class EditorFormInterceptor : public QWebEngineUrlRequestInterceptor
{
public:
    explicit EditorFormInterceptor(CloudAccountPage& page);

    void interceptRequest(QWebEngineUrlRequestInfo& info) override;

private:
    CloudAccountPage& _page;
};

/// A form the integrator posted into an editor frame.
struct EditorForm
{
    QUrl url; ///< Where the form went, with the frame's id as the fragment.
    QByteArray body;
};

/// The editor frame that CODA's page went into.
struct EditorFrame
{
    QString id; ///< Names the session in the frame's messages.
    QUrl origin; ///< The origin of the frame.
    QByteArray parts; ///< The parts of a long message from the frame, so far.
};

/// A page in a cloud account window. It keeps the integrator's form posted for the document at
/// load, and finds the editor's iframe the form went to. It injects a script there that builds
/// CODA's editor page.
class CloudAccountPage : public QWebEnginePage
{
public:
    CloudAccountPage(const QUrl& accountUrl, QWebEngineProfile* profile, const QString& accountId,
                     QObject* parent);
    ~CloudAccountPage() override;

    void open(const QUrl& accountUrl);

    const QUrl& integratorOrigin() const { return _integratorOrigin; }
    bool opensInServerEditor(QUrl const & origin) const;
    void keepForm(const QUrl& url, const QByteArray& form);
    std::optional<QByteArray> receiveMessage(const QUrl& origin, const QString& kind,
                                             const QByteArray& message);
    bool readyToClose();
    bool hasUnsavedWork() const;
    const QString& accountId() const { return _accountId; }
    bool showsDocument();
    void keepServerEditorUrl(const QUrl& url) { _serverEditorUrl = url; }
    bool isSecondServerFrame(const QWebEngineUrlRequestInfo& info);

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void openNewWindow(QWebEngineNewWindowRequest& request);
    void handOverDownload(QWebEngineDownloadRequest* download);
    void saveDownload(QWebEngineDownloadRequest* download);
    void closeAfterDownload(const QPointer<QWebEngineDownloadRequest>& pending);
    void closeWindowLater();
    void askToSaveLocally(bool hasUploadPending);
    void showCover(const QString& text);
    void askCredentials(const QUrl& requestUrl, QAuthenticator* authenticator);
    void finishLoad(const QWebEngineLoadingInfo& info);
    void checkEmptyLoad(QWebEngineLoadingInfo::LoadStatus status);
    void refuseRedirect(const QUrl& target);
    void readProviderReplies(const QUrl& accountUrl, QNetworkAccessManager* network,
                             const std::vector<QNetworkReply*>& replies);
    void openSignInWindow(const QUrl& url);
    void finishSignIn(const QUrl& url, bool ok);
    void cancelSignIn();
    bool hasOpenDocument();
    void closeAfterCancelledSignIn();
    void openSettingsDialog(const QString& section);
    void closeSettingsDialog();
    void registerEmptyCoolPageScript();
    void allowPasteOnPasteKey(QObject * watched, QKeyEvent const & event);
    void findEditorFrame();
    void putCodaPageIn(QWebEngineFrame& frame);
    void useServerEditor(QString const & reason);
    void showServerEditorNotice(QUrl const & origin, QString const & reason);
    std::optional<QByteArray> callBridge(const QString& method, const QString& argumentsJson);
    void releaseParkedClose();

    QUrl _integratorOrigin; ///< The origin of the account's first page.
    QString _accountId; ///< The id of the cloud account, or empty when the window has none.
    bool _firstPageLoaded = false;
    bool _isNewWindow = false; ///< The page was opened by another page's window.open or link.
    bool _isShownEmpty = false; ///< The window came from window.open('') and is shown.
    bool _isFirstLoadDownload = false; ///< The window's first load is a download, and it closes.
    // The shown window is hidden while an about: address loads in it:
    bool _hiddenForEmptyLoad = false;
    bool _saveDialogOpen = false; ///< A save dialog for one of the page's downloads is open.
    bool _loginDialogOpen = false; ///< A login dialog for one of the page's requests is open.
    bool _isLoginRefused = false; ///< A first page login was cancelled, so the window closes.
    QDeadlineTimer _downloadPause; ///< The page's downloads are refused until this expires.
    /// True from a login accepted during the first page's load until that load ends.
    bool _loadingAfterLogin = false;
    /// Text and a busy bar over the view, while the first page waits for a login,
    /// or while a new window waits for its download.
    QPointer<QWidget> _cover;
    EditorForm _keptForm;
    QUrl _serverEditorUrl; ///< Where the last form for the server's editor went.
    QTimer _editorCheck;
    int _editorChecksLeft = 0;
    EditorFrame _frame;
    coda::DocumentData _document; ///< The document the editor frame shows.
    std::unique_ptr<Bridge> _bridge; ///< Takes the frame's messages. It refers to _document.
    bool _closeWaitsForSave = false; ///< A close of the window waits for the save under way.
    // The origins whose documents open in the server's own editor, with the reason of each:
    std::map<QString, QString> _serverEditorReasons;

    // A sign-in at an identity provider runs in a sign-in window with this page's profile. Once
    // back on the account's origin, the window closes and its last page loads in this page.
    struct
    {
        QPointer<QWebEngineView> window; ///< Open while a sign-in on another site is under way.
        bool isDone = false; ///< A sign-in in the sign-in window reached the account's site.

        /// The origin the account names as its sign-in provider, if any. open() asks the
        /// account for it through WebFinger or discovery, before the first page loads.
        /// acceptNavigationRequest() opens a script's navigation to it in the sign-in window.
        /// Qt reports a script's navigation as a link click, so one to any other site opens in
        /// the system browser. An HTTP redirect is checked by Uri::isSignInRequest instead.
        QUrl provider;
    } _signIn;

    QPointer<QDialog> _settingsDialog;
};

/// A cloud account window, which closes only after the editor frame's page saved its document:
class CloudAccountWindow: public QMainWindow {
public:
    explicit CloudAccountWindow(QWidget * parent);

    void setPage(CloudAccountPage * page) { _page = page; }
    CloudAccountPage* page() const { return _page; }
    void setView(QWebEngineView * view);
    void showNotice(QString const & text, std::function<void()> const & dontShowAgain);
    void hideNotice() { _notice->hide(); }
    std::shared_ptr<const bool> isClosing() const { return _isClosing; }

protected:
    void closeEvent(QCloseEvent * event) override;

private:
    QPointer<CloudAccountPage> _page;
    /// Set once a close is accepted. It outlives the window, as Qt can call a script's
    /// callback while it destroys the page.
    std::shared_ptr<bool> _isClosing = std::make_shared<bool>(false);
    QWidget * _notice;
    QLabel * _noticeText;
    std::function<void()> _dontShowNoticeAgain;
};

/// A page for a sign-in through another site, such as an identity provider. It shares the account
/// window's profile, so the account window gets the cookies that the sign-in sets.
class SignInPage : public QWebEnginePage
{
public:
    SignInPage(const QUrl& accountOrigin, QWebEngineProfile* profile, QObject* parent);

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override;
    QStringList chooseFiles(FileSelectionMode mode, const QStringList& oldFiles,
                            const QStringList& acceptedMimeTypes) override;

private:
    void refuseDownload(QWebEngineDownloadRequest* download);

    QUrl _accountOrigin;
};

/// Shows only the settings page. A web link opens in the system browser.
class SettingsPage : public QWebEnginePage
{
public:
    explicit SettingsPage(QObject* parent);

    static QUrl settingsPageUrl();

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override;
};

/// Its bridge has no document.
class SettingsDialog : public QDialog
{
public:
    explicit SettingsDialog(QWidget* parent);

    QWebEngineView* view() const { return _view; }
    Bridge* bridge() const { return _bridge.get(); }

private:
    coda::DocumentData _document;
    QWebEngineView* _view;
    // The bridge refers to _document, so it is the last member and is destroyed first.
    std::unique_ptr<Bridge> _bridge;
};

/// The pages with an editor frame, by the session of the frame.
std::map<QString, CloudAccountPage*> PagesBySession;

CloudAccountWindow* makeAccountWindow(const QUrl& accountUrl, QWebEngineProfile* profile,
                                      const QString& accountId)
{
    // The account window has no parent, so that it outlives the window it was opened from, and is
    // always asked before it closes:
    auto* window = new CloudAccountWindow(nullptr);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->resize(ACCOUNT_WINDOW_SIZE);

    auto* view = new QWebEngineView(window);
    auto * page = new CloudAccountPage(accountUrl, profile, accountId, view);
    view->setPage(page);
    WebView::followUIZoom(view);
    window->setPage(page);
    window->setView(view);
    QObject::connect(view, &QWebEngineView::titleChanged, window, &QWidget::setWindowTitle);

    return window;
}

/// The scheme, host and port of url. Chromium leaves out the scheme's default port, so we do too.
QUrl originOf(const QUrl& url)
{
    // blob:https://site.example/id has the origin https://site.example.
    const bool isBlob = url.scheme() == "blob";
    const QUrl address = isBlob ? QUrl(url.path(QUrl::FullyEncoded)) : url;
    const QUrl::FormattingOptions originOnly = QUrl::RemoveUserInfo
                                               | QUrl::RemovePath
                                               | QUrl::RemoveQuery
                                               | QUrl::RemoveFragment;

    QUrl origin = address.adjusted(originOnly);
    const bool isDefaultHttpsPort = origin.scheme() == "https" && origin.port() == 443;
    const bool isDefaultHttpPort = origin.scheme() == "http" && origin.port() == 80;

    if (isDefaultHttpsPort || isDefaultHttpPort)
        origin.setPort(-1);
    return origin;
}

/// Returns the name to save a download under, with no folders, no control or format
/// characters, and no leading dot.
QString downloadNameOf(const QWebEngineDownloadRequest* download)
{
    const QRegularExpression hiddenCharacters(QStringLiteral("[\\p{Cc}\\p{Cf}]"));
    const QRegularExpression leadingDotsAndSpaces(QStringLiteral("^[.\\s]+"));
    QString name = QFileInfo(download->suggestedFileName()).fileName();
    name.replace(hiddenCharacters, QStringLiteral("_"));
    name.remove(leadingDotsAndSpaces);
    if (name.isEmpty())
        name = QStringLiteral("download");

    return name;
}

/// Shows a warning box over window. The text is plain, as it can hold addresses from a server.
void showReason(QWidget* window, const QString& title, const QString& text)
{
    // Closing window deletes the box, so it is not on the stack.
    const QPointer<QMessageBox> box =
        new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, window);
    box->setTextFormat(Qt::PlainText);
    box->exec();
    delete box;
}

/// Other schemes would open other apps, so only web and mail addresses go to the system.
void openInSystemBrowser(const QUrl& url)
{
    const std::string address = url.toString().toStdString();
    const bool isWebAddress = Uri::isWebAddress(address) || url.scheme() == "mailto";
    if (!isWebAddress)
    {
        LOG_WRN("account window: refused: the link is not a web address: "
                << url.toString(QUrl::RemoveUserInfo).toStdString());
        return;
    }

    QDesktopServices::openUrl(url);
}

/// The frame whose address is url, searched from frame down.
std::optional<QWebEngineFrame> findFrame(const QWebEngineFrame& frame, const QUrl& url)
{
    if (frame.url() == url)
        return frame;

    for (const QWebEngineFrame& child : frame.children())
    {
        std::optional<QWebEngineFrame> found = findFrame(child, url);
        if (found)
            return found;
    }

    return std::nullopt;
}

/// Whether a frame under frame is on origin. The frame at skipUrl and its children do not count.
bool hasOtherFrameOn(const QWebEngineFrame& frame, const QUrl& origin, const QUrl& skipUrl)
{
    if (frame.url() == skipUrl)
        return false;

    if (originOf(frame.url()) == origin)
        return true;

    const auto isOn = [&origin, &skipUrl](const QWebEngineFrame& child) {
        return hasOtherFrameOn(child, origin, skipUrl);
    };

    const QList<QWebEngineFrame> children = frame.children();
    return std::any_of(children.begin(), children.end(), isOn);
}

EditorFormInterceptor::EditorFormInterceptor(CloudAccountPage& page)
    : QWebEngineUrlRequestInterceptor(&page)
    , _page(page)
{
}

void EditorFormInterceptor::interceptRequest(QWebEngineUrlRequestInfo& info)
{
    const bool isIFrame = info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeSubFrame;
    const bool isPost = info.requestMethod() == "POST";
    const bool isEditorPage = info.requestUrl().path().endsWith("/cool.html");
    const bool isInIntegratorWindow = originOf(info.firstPartyUrl()) == _page.integratorOrigin();
    const bool isPostedByIntegrator = originOf(info.initiator()) == _page.integratorOrigin();
    const bool isIntegratorForm = isPost && isEditorPage && isPostedByIntegrator;
    if (isIFrame && !isIntegratorForm && _page.isSecondServerFrame(info))
    {
        LOG_WRN("account window: refused: a second frame on the editor frame's origin");
        info.block(true);
        return;
    }

    if (!isIFrame || !isPost || !isEditorPage)
        return;

    // The redirected request comes here again, with the id and without the body.
    const bool hasFrameId = info.requestUrl().fragment().startsWith(FRAME_ID_PREFIX);
    if (hasFrameId)
        return;
    if (info.requestUrl().fragment().toStdString() == EditorFrameScripts::serverEditorFragment) {
        return;
    }

    if (!isInIntegratorWindow || !isPostedByIntegrator)
    {
        LOG_WRN("account window: refused: a form for an editor frame came from another page "
                "than the integrator's");
        return;
    }

    // A server without client document loading gets the form into its own editor (with the notice
    // shown only for its first document in the window):
    if (_page.opensInServerEditor(originOf(info.requestUrl()))) {
        LOG_INF(
            "account window: the server allows no client document loading, so the form goes to the "
            "server's own editor");
        QUrl frameUrl = info.requestUrl();
        frameUrl.setFragment(QString::fromStdString(EditorFrameScripts::serverEditorFragment));
        _page.keepServerEditorUrl(frameUrl);
        info.redirect(frameUrl);
        return;
    }

    QIODevice* body = info.requestBody();
    if (!body)
    {
        LOG_WRN("account window: refused: the form posted into an editor frame has no body");
        return;
    }

    body->open(QIODevice::ReadOnly);
    // Qt WebEngine returns the same first bytes on every read in pieces,
    // so readAll() never ends (it's a bug). One read takes the whole body.
    const QByteArray form = body->read(MAX_FORM_BYTES + 1);
    if (form.size() > MAX_FORM_BYTES)
    {
        LOG_WRN("account window: refused: the form posted into an editor frame is at least "
                << form.size() << " bytes, over the limit of " << MAX_FORM_BYTES << " bytes");
        return;
    }

    QUrl frameUrl = info.requestUrl();
    frameUrl.setFragment(FRAME_ID_PREFIX + QUuid::createUuid().toString(QUuid::Id128));

    LOG_DBG("account window: kept the " << form.size()
                                        << "-byte form posted into an editor frame");
    _page.keepForm(frameUrl, form);
    info.redirect(frameUrl);
}

SignInPage::SignInPage(const QUrl& accountOrigin, QWebEngineProfile* profile, QObject* parent)
    : QWebEnginePage(profile, parent)
    , _accountOrigin(accountOrigin)
{
    // Only web addresses leave the app, and only through openInSystemBrowser.
    settings()->setUnknownUrlSchemePolicy(QWebEngineSettings::DisallowUnknownUrlSchemes);

    // A target="_blank" link or a window.open call on the provider's pages, such as a help
    // page, opens in the system browser, as in the account window.
    const auto openInBrowser = [](QWebEngineNewWindowRequest& request) {
        if (!request.isUserInitiated())
        {
            LOG_WRN("sign-in window: refused: a page opened a window without a click");
            return;
        }

        openInSystemBrowser(request.requestedUrl());
    };

    const auto refusePermission = [](const QWebEnginePermission& permission) {
        LOG_WRN("sign-in window: refused: a page asked for a permission");
        permission.deny();
    };

    connect(this, &QWebEnginePage::newWindowRequested, this, openInBrowser);
    connect(this, &QWebEnginePage::permissionRequested, this, refusePermission);
    connect(profile, &QWebEngineProfile::downloadRequested, this, &SignInPage::refuseDownload);
}

bool SignInPage::acceptNavigationRequest(const QUrl& url, NavigationType /*type*/,
                                         bool isMainFrame)
{
    const QUrl origin = originOf(url);
    const bool isHttps = url.scheme() == "https";
    const bool isAccountOrigin = origin == _accountOrigin;
    if (!isMainFrame || isHttps || isAccountOrigin)
        return true;

    LOG_WRN("sign-in window: refused: " << origin.toString().toStdString()
                                        << " is neither https nor the account's origin");
    return false;
}

QStringList SignInPage::chooseFiles(FileSelectionMode /*mode*/, const QStringList& /*oldFiles*/,
                                    const QStringList& /*acceptedMimeTypes*/)
{
    LOG_WRN("sign-in window: refused: a page asked for files");
    return QStringList();
}

void SignInPage::refuseDownload(QWebEngineDownloadRequest* download)
{
    // The profile reports downloads from every page on it, the account
    // window's too, so only the ones this page started are cancelled.
    if (download->page() != this)
        return;

    LOG_WRN("sign-in window: refused: a page started a download");
    download->cancel();
}

CloudAccountPage::CloudAccountPage(const QUrl& accountUrl, QWebEngineProfile* profile,
                                   const QString& accountId, QObject* parent)
    : QWebEnginePage(profile, parent)
    , _integratorOrigin(originOf(accountUrl))
    , _accountId(accountId)
{
    // Only web addresses leave the app, and only through openInSystemBrowser.
    settings()->setUnknownUrlSchemePolicy(QWebEngineSettings::DisallowUnknownUrlSchemes);

    setUrlRequestInterceptor(new EditorFormInterceptor(*this));
    registerEmptyCoolPageScript();

    _editorCheck.setInterval(EDITOR_CHECK_INTERVAL);
    connect(&_editorCheck, &QTimer::timeout, this, &CloudAccountPage::findEditorFrame);
    connect(this, &QWebEnginePage::loadingChanged, this, &CloudAccountPage::finishLoad);
    connect(this, &QWebEnginePage::newWindowRequested, this, &CloudAccountPage::openNewWindow);
    connect(this, &QWebEnginePage::authenticationRequired, this, &CloudAccountPage::askCredentials);
    // A page's write to the clipboard goes through, but its read of the clipboard fails at once (so
    // that a paste only takes what the user pastes with their own key press), while other
    // permissions stay unanswered:
    settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    connect(this, &QWebEnginePage::permissionRequested, this, refuseClipboardRead);
    connect(profile, &QWebEngineProfile::downloadRequested, this,
            &CloudAccountPage::handOverDownload);
}

/// Asks for a user name and password when the account's server wants them, as a browser does.
void CloudAccountPage::askCredentials(const QUrl& requestUrl, QAuthenticator* authenticator)
{
    if (originOf(requestUrl) != _integratorOrigin)
    {
        LOG_WRN("account window: login refused: the request is not on the account's site");
        *authenticator = QAuthenticator();
        return;
    }

    if (_loginDialogOpen)
    {
        LOG_WRN("account window: login refused: a login dialog is open");
        *authenticator = QAuthenticator();
        return;
    }

    if (_isLoginRefused)
    {
        LOG_DBG("account window: login refused: the window closes after a cancelled login");
        *authenticator = QAuthenticator();
        return;
    }

    const QPointer<CloudAccountPage> self(this);
    QWebEngineView* view = QWebEngineView::forPage(this);
    const QString host = requestUrl.host();

    // The first page stays empty until the login is done, so the view says what it waits for.
    // The page's request waits for the dialog's answer, so the bar shows only after OK.
    QPointer<QProgressBar> busy;
    // A window that only downloads keeps its "Downloading" cover.
    const bool isCovered = !_firstPageLoaded || _cover;
    if (isCovered && !_isFirstLoadDownload)
    {
        showCover(QObject::tr("Signing in to %1...").arg(host));
        busy = _cover->findChild<QProgressBar*>();
    }

    QString question = QObject::tr("%1 asks for a user name and password.").arg(host);
    if (requestUrl.scheme() != "https")
        question += '\n' + QObject::tr("Not secure: the connection is not encrypted.");

    const QPointer<QDialog> dialog = new QDialog(view);
    dialog->setWindowTitle(QObject::tr("Sign in - %1").arg(host));

    QLabel* explanation = new QLabel(question);
    explanation->setTextFormat(Qt::PlainText);

    QLineEdit* userName = new QLineEdit;
    QLineEdit* password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    QDialogButtonBox* buttons = new QDialogButtonBox;
    buttons->setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

    QFormLayout* form = new QFormLayout(dialog);
    form->addRow(explanation);
    form->addRow(QObject::tr("User name:"), userName);
    form->addRow(QObject::tr("Password:"), password);
    form->addRow(buttons);

    _loginDialogOpen = true;
    const int result = dialog->exec();
    const bool accepted = dialog && result == QDialog::Accepted;
    const QString user = accepted ? userName->text() : QString();
    const QString secret = accepted ? password->text() : QString();

    if (dialog)
        dialog->deleteLater();

    // Closing the account window during exec() deletes this page, and the login with it.
    if (!self)
    {
        LOG_DBG("account window: closed while it asked for a login");
        return;
    }

    _loginDialogOpen = false;

    // After a login for the first page, the cover stays until that page's load ends.
    _loadingAfterLogin = accepted && !_firstPageLoaded && isLoading();
    if (!_loadingAfterLogin && !_isFirstLoadDownload)
        delete _cover;
    else if (busy)
        busy->show();

    if (!accepted)
    {
        LOG_DBG("account window: login cancelled by the user");
        *authenticator = QAuthenticator();
        if (!_firstPageLoaded)
        {
            _isLoginRefused = true;
            QTimer::singleShot(0, this, &CloudAccountPage::closeAfterCancelledSignIn);
        }

        return;
    }

    authenticator->setUser(user);
    authenticator->setPassword(secret);
}

/// The login cover keeps the size of the view it covers.
bool CloudAccountPage::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        allowPasteOnPasteKey(watched, *static_cast<QKeyEvent *>(event));
    }

    const bool isResize = event->type() == QEvent::Resize;
    if (!isResize || !_cover)
        return QWebEnginePage::eventFilter(watched, event);

    QWebEngineView* view = QWebEngineView::forPage(this);
    if (watched == view)
        _cover->setGeometry(view->rect());

    return QWebEnginePage::eventFilter(watched, event);
}

void CloudAccountPage::finishLoad(const QWebEngineLoadingInfo& info)
{
    // The frame that opened this window can load an about: address into it (which Qt does not pass
    // to acceptNavigationRequest) and write into it with its own origin:
    if (_isNewWindow && Uri::isEmptyAddress(info.url().toString().toStdString())) {
        checkEmptyLoad(info.status());
    }

    if (info.status() == QWebEngineLoadingInfo::LoadStartedStatus)
        return;

    const bool isAfterLogin = std::exchange(_loadingAfterLogin, false);
    const bool isFailed = info.status() == QWebEngineLoadingInfo::LoadFailedStatus;
    const bool isHttpStatus = info.errorDomain() == QWebEngineLoadingInfo::HttpStatusCodeDomain;

    // Chromium can send the NTLM login on a spare HTTP/2 connection, which IIS resets.
    // The page then fails once, and a second load goes over HTTP/1.1 and works.
    if (isAfterLogin && isFailed && !isHttpStatus)
    {
        LOG_WRN("account window: the page failed after a login with error "
                << info.errorDomain() << "/" << info.errorCode() << ", loading it again");
        triggerAction(QWebEnginePage::Reload);
        return;
    }

    // The window that only downloads keeps its cover until the download ends.
    if (!_isFirstLoadDownload)
        delete _cover;

    // An empty window loads about:blank before its opener gives it an address.
    const bool isSucceeded = info.status() == QWebEngineLoadingInfo::LoadSucceededStatus;
    const bool isEmpty = Uri::isEmptyAddress(info.url().toString().toStdString());
    _firstPageLoaded |= isSucceeded && !isEmpty;
}

// The shown window stays hidden while an about: address loads, and comes back only when the loaded
// document has the account's origin (checked in a world that the page's scripts cannot change):
void CloudAccountPage::checkEmptyLoad(QWebEngineLoadingInfo::LoadStatus status) {
    QPointer<QWidget> const window = QWebEngineView::forPage(this)->window();
    if (status == QWebEngineLoadingInfo::LoadStartedStatus) {
        _hiddenForEmptyLoad = _hiddenForEmptyLoad || window->isVisible();
        window->hide();
        return;
    }
    if (!std::exchange(_hiddenForEmptyLoad, false)) {
        return;
    }
    QUrl const integratorOrigin = _integratorOrigin;
    runJavaScript(
        QStringLiteral("self.origin"), QWebEngineScript::ApplicationWorld,
        [window, integratorOrigin](QVariant const & origin) {
            // An invalid result comes while the page goes away:
            if (!window || !origin.isValid()) {
                return;
            }
            if (originOf(QUrl(origin.toString())) == integratorOrigin) {
                window->show();
            } else {
                LOG_WRN("account window: refused: a frame from another site filled a new window");
                QTimer::singleShot(0, window.data(), &QWidget::close);
            }
        });
}

CloudAccountPage::~CloudAccountPage()
{
    releaseParkedClose();
    PagesBySession.erase(_frame.id);
}

/// A close that waits for the save under way stops waiting (as when a document tab is detached, the
/// callback goes with the bridge, so the wait cursor that the bridge set is restored here):
void CloudAccountPage::releaseParkedClose() {
    if (!_closeWaitsForSave) {
        return;
    }
    _closeWaitsForSave = false;
    _bridge->onSaveComplete(nullptr);
    QApplication::restoreOverrideCursor();
}

/// The engine holds edits or a save for the last document, also after its editor frame is gone.
bool CloudAccountPage::hasUnsavedWork() const
{
    return _bridge && (_bridge->isModified() || _bridge->isSaveInFlight());
}

/// The editor frame went away. Its unsaved edits, or a save the server does not have yet, are only
/// in the engine, so a box asks the user to save the document on this computer.
void CloudAccountPage::askToSaveLocally(bool hasUploadPending) {
    const bool hasEdits = _bridge->isModified() || hasUploadPending;
    if (!hasEdits || _bridge->isReadyToClose()) {
        LOG_DBG("account window: the editor frame went away with nothing to save");
        return;
    }

    const QString title = QObject::tr("Changes not saved");
    const QString text = QObject::tr(
        "The document closed before your latest changes could reach the server. They are still "
        "here. Save them on this computer, then upload the file to the server.");
    QWidget* window = QWebEngineView::forPage(this)->window();
    const auto appDocId = _document._appDocId;

    // With one button, the box has no way to cancel: Escape and its close button press it too.
    const QPointer<QMessageBox> box =
        new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::NoButton, window);
    box->setTextFormat(Qt::PlainText);
    box->addButton(QObject::tr("Save Locally..."), QMessageBox::AcceptRole);
    box->exec();
    const bool isWindowGone = box.isNull();
    delete box;

    if (isWindowGone)
        return;

    // A new editor frame replaces the document while the box is open.
    const bool isSameDocument = _bridge && _document._appDocId == appDocId;
    if (!isSameDocument) {
        LOG_WRN("account window: the document left the editor frame while the box was open");
        return;
    }

    LOG_INF("account window: the editor frame went away with unsaved edits");
    _bridge->cool(QStringLiteral("uno .uno:SaveAs"));
}

/// Whether the window can close now, or else first asks the editor frame's page to save its
/// document (and the window closes again once the page is done):
bool CloudAccountPage::readyToClose() {
    if (!_bridge)
        return true;

    if (_bridge->isReadyToClose()) {
        _bridge->sendCollabBye();
        return true;
    }

    if (_bridge->isSaveInFlight()) {
        // The save that is under way decides, as it does for a document tab:
        QPointer<QWidget> window = QWebEngineView::forPage(this)->window();
        _closeWaitsForSave = true;
        _bridge->closeWaitsForSave([window, page = QPointer<CloudAccountPage>(this)](bool saved) {
            if (page) {
                page->_closeWaitsForSave = false;
            }
            if (saved && window) {
                window->close();
            }
        });
    } else {
        _bridge->saveAndClose();
    }
    return false;
}

CloudAccountWindow::CloudAccountWindow(QWidget * parent):
    QMainWindow(parent), _notice(new QWidget), _noticeText(new QLabel) {}

void CloudAccountWindow::setView(QWebEngineView * view) {
    _noticeText->setTextFormat(Qt::PlainText);
    _noticeText->setWordWrap(true);
    _noticeText->setForegroundRole(QPalette::ToolTipText);
    auto * close = new QToolButton;
    close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    close->setAutoRaise(true);
    close->setToolTip(QObject::tr("Close"));
    connect(close, &QToolButton::clicked, _notice, &QWidget::hide);
    auto * dontShowAgain = new QPushButton(QObject::tr("Don't show again"));
    connect(dontShowAgain, &QPushButton::clicked, _notice, [this] {
        _dontShowNoticeAgain();
        _notice->hide();
    });
    auto * noticeLayout = new QHBoxLayout(_notice);
    noticeLayout->addWidget(_noticeText, 1);
    noticeLayout->addWidget(dontShowAgain, 0, Qt::AlignTop);
    noticeLayout->addWidget(close, 0, Qt::AlignTop);
    _notice->setAutoFillBackground(true);
    _notice->setBackgroundRole(QPalette::ToolTipBase);
    _notice->hide();

    auto * central = new QWidget(this);
    auto * layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(_notice);
    layout->addWidget(view, 1);
    setCentralWidget(central);
}

void CloudAccountWindow::showNotice(
    QString const & text, std::function<void()> const & dontShowAgain)
{
    _noticeText->setText(text);
    _dontShowNoticeAgain = dontShowAgain;
    _notice->show();
}

void CloudAccountWindow::closeEvent(QCloseEvent * event) {
    if (_page && !_page->readyToClose()) {
        event->ignore();
        return;
    }
    *_isClosing = true;
    QMainWindow::closeEvent(event);
}

bool CloudAccountPage::acceptNavigationRequest(const QUrl& url, NavigationType type,
                                               bool isMainFrame)
{
    const bool isOtherSite = originOf(url) != _integratorOrigin;
    if (!isMainFrame || !isOtherSite)
        return true;

    const QUrl target = originOf(url);
    const std::string from = _integratorOrigin.toString().toStdString();
    const std::string to = target.toString().toStdString();
    const bool isRedirect = type == NavigationTypeRedirect;
    const bool isWithinSite = Uri::isWithinSite(from, to);
    const bool isSignIn = Uri::isSignInRequest(url.toString().toStdString(), from);
    const bool isProvider = !_signIn.provider.isEmpty() && target == _signIn.provider;
    const bool isSignInRedirect = isRedirect && !isWithinSite && isSignIn;
    const bool isProviderNavigation = !isRedirect && isProvider;
    const bool openedEmpty = Uri::isEmptyAddress(this->url().toString().toStdString());
    const bool isFirstRedirectAway = isRedirect && !isWithinSite && !_firstPageLoaded;
    if (isSignInRedirect || isProviderNavigation)
    {
        LOG_INF("account window: a sign-in on another site opens in a sign-in window");
        QTimer::singleShot(0, this, [this, url]() { openSignInWindow(url); });
        goto refuse;
    }

    if (isFirstRedirectAway && _isNewWindow)
    {
        LOG_INF("account window: a new window redirects to another site, opening the browser");
        openInSystemBrowser(url);
        closeWindowLater();
        return false;
    }

    if (isFirstRedirectAway)
    {
        LOG_WRN("account window: refused: the account address redirects to another site");
        QTimer::singleShot(0, this, [this, target]() { refuseRedirect(target); });
        return false;
    }

    if (isRedirect && !_firstPageLoaded)
    {
        _integratorOrigin = target;
        LOG_INF("account window: the account address redirects within its site");
        return true;
    }

    if (type != NavigationTypeLinkClicked)
    {
        LOG_WRN("account window: refused: the window would leave the integrator's site for "
                << url.toString(QUrl::RemoveUserInfo).toStdString());
        goto refuse;
    }

    LOG_INF("account window: opening a link in the system browser");
    openInSystemBrowser(url);

    if (!_firstPageLoaded && openedEmpty)
    {
        LOG_INF("account window: closing the empty window whose address went to the browser");
        closeWindowLater();
    }

refuse:
    // Qt WebEngine drops the page's scripts after it refuses a link click, which includes a
    // script's navigation, so the emptying script is registered again for the next document.
    QTimer::singleShot(0, this, &CloudAccountPage::registerEmptyCoolPageScript);
    return false;
}

/// The account's first page loads only once the account has named its sign-in provider,
/// as a page such as OpenCloud's starts a sign-in as soon as it loads.
void CloudAccountPage::open(const QUrl& accountUrl)
{
    const std::string origin = _integratorOrigin.toString().toStdString();
    const std::vector<std::string> addresses = Uri::signInProviderLookups(origin);
    if (addresses.empty())
    {
        LOG_WRN("account window: the account's sign-in provider cannot be asked for");
        load(accountUrl);
        return;
    }

    auto* network = new QNetworkAccessManager(this);
    std::vector<QNetworkReply*> replies;
    for (const std::string& address : addresses)
    {
        QNetworkRequest request(QUrl(QString::fromStdString(address)));
        request.setTransferTimeout(PROVIDER_LOOKUP_TIMEOUT);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::UserVerifiedRedirectPolicy);
        QNetworkReply* reply = network->get(request);
        // Qt stops reading a reply once its buffer holds one byte over the limit.
        reply->setReadBufferSize(PROVIDER_REPLY_MAX_BYTES + 1);

        const auto followWithinSite = [origin, reply](const QUrl& target) {
            const std::string to = originOf(target).toString().toStdString();
            if (!Uri::isWithinSite(origin, to))
            {
                LOG_WRN("account window: a sign-in provider lookup redirects to another site");
                reply->abort();
                return;
            }

            reply->redirectAllowed();
        };

        const auto limitSize = [reply]() {
            if (reply->bytesAvailable() <= PROVIDER_REPLY_MAX_BYTES)
                return;

            LOG_WRN("account window: a sign-in provider lookup is over the limit of "
                    << PROVIDER_REPLY_MAX_BYTES << " bytes");
            reply->abort();
        };

        connect(reply, &QNetworkReply::redirected, this, followWithinSite);
        connect(reply, &QNetworkReply::readyRead, this, limitSize);
        replies.push_back(reply);
    }

    const auto stopLookups = [replies]() {
        for (QNetworkReply* reply : replies)
        {
            if (reply->isFinished())
                continue;

            LOG_WRN("account window: a sign-in provider lookup took too long");
            reply->abort();
        }
    };

    QTimer::singleShot(PROVIDER_LOOKUP_DEADLINE, network, stopLookups);

    const auto readReplies = [this, accountUrl, network, replies]() {
        readProviderReplies(accountUrl, network, replies);
    };

    for (QNetworkReply* reply : replies)
        connect(reply, &QNetworkReply::finished, this, readReplies);
}

void CloudAccountPage::readProviderReplies(const QUrl& accountUrl, QNetworkAccessManager* network,
                                           const std::vector<QNetworkReply*>& replies)
{
    // This runs as each reply finishes. It reads them once both have, in the order they were
    // sent, so the WebFinger reply wins over the discovery document.
    const bool isAllFinished = std::ranges::all_of(replies, &QNetworkReply::isFinished);
    if (!isAllFinished)
        return;

    for (QNetworkReply* reply : replies)
    {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool isAnswered = reply->error() == QNetworkReply::NoError && status == 200;
        if (!isAnswered)
            continue;

        const std::string provider = Uri::signInProviderOrigin(reply->readAll().toStdString());
        if (provider.empty())
            continue;

        _signIn.provider = originOf(QUrl(QString::fromStdString(provider)));
        LOG_INF("account window: the account's sign-in provider is " << provider);
        break;
    }

    network->deleteLater();
    load(accountUrl);
}

void CloudAccountPage::openSignInWindow(const QUrl& url)
{
    if (_signIn.window)
    {
        LOG_INF("account window: a sign-in window is open, raising it");
        _signIn.window->raise();
        _signIn.window->activateWindow();
        return;
    }

    QWidget* window = QWebEngineView::forPage(this)->window();
    auto* view = new QWebEngineView(window);
    view->setWindowFlag(Qt::Window);
    view->setAttribute(Qt::WA_DeleteOnClose);
    view->setGeometry(window->geometry());

    auto* page = new SignInPage(_integratorOrigin, profile(), view);
    view->setPage(page);
    WebView::followUIZoom(view);

    const auto showHost = [view](const QUrl& current) {
        const QString title = QObject::tr("Sign in - %1");
        view->setWindowTitle(title.arg(current.host()));
    };

    const auto checkSignIn = [this, page](bool ok) {
        finishSignIn(page->url(), ok);
    };

    connect(view, &QWebEngineView::urlChanged, view, showHost);
    connect(page, &QWebEnginePage::loadFinished, this, checkSignIn);
    connect(view, &QObject::destroyed, this, &CloudAccountPage::cancelSignIn);

    LOG_INF("account window: opening a sign-in window");
    _signIn.window = view;
    view->load(url);
    view->show();
}

void CloudAccountPage::finishSignIn(const QUrl& url, bool ok)
{
    const std::string from = _integratorOrigin.toString().toStdString();
    const std::string to = originOf(url).toString().toStdString();
    const bool isAccountSite = Uri::isWithinSite(from, to);
    if (!ok || !isAccountSite)
        return;

    // After this, closing the sign-in window cancels nothing, and its later loads do nothing.
    _signIn.isDone = true;
    _signIn.window->disconnect(this);
    _signIn.window->page()->disconnect(this);
    _signIn.window->close();

    // Loading would replace the page and the editor frame in it, with the document's unsaved edits.
    if (hasOpenDocument())
    {
        LOG_INF("account window: the sign-in is done, and the page with the open document stays");
        return;
    }

    _integratorOrigin = originOf(url);
    LOG_INF("account window: the sign-in is done, loading its page in the account window");
    load(url);
}

bool CloudAccountPage::hasOpenDocument()
{
    const bool hasEditorFrame = findFrame(mainFrame(), _keptForm.url).has_value();
    return !_frame.id.isEmpty() && hasEditorFrame;
}

/// The editor frame shows CODA's editor or the server's editor.
bool CloudAccountPage::showsDocument()
{
    const auto isShown = [this](const QUrl& url) {
        return !url.isEmpty() && findFrame(mainFrame(), url).has_value();
    };

    return isShown(_keptForm.url) || isShown(_serverEditorUrl);
}

void CloudAccountPage::cancelSignIn()
{
    if (_signIn.isDone)
    {
        LOG_INF("account window: a sign-in window was closed after a sign-in was done");
        return;
    }

    // Closing the account window would lose the document's unsaved edits.
    if (hasOpenDocument())
    {
        LOG_INF("account window: the sign-in was cancelled, and the open document stays");
        return;
    }

    LOG_INF("account window: the sign-in was cancelled before the account opened");
    QTimer::singleShot(0, this, &CloudAccountPage::closeAfterCancelledSignIn);
}

/// The window would stay empty, so it says why and closes.
void CloudAccountPage::refuseRedirect(const QUrl& target)
{
    const QPointer<QWidget> window = QWebEngineView::forPage(this)->window();
    const QString title = QObject::tr("Account not opened");
    const QString text = QObject::tr("%1 redirected to %2, so the account was not opened.");
    const QString from = _integratorOrigin.toString();

    showReason(window, title, text.arg(from, target.toString()));
    if (window)
        window->close();
}

/// The window would stay empty, so it closes, and says why unless a page opened it.
void CloudAccountPage::closeAfterCancelledSignIn()
{
    const QPointer<QWidget> window = QWebEngineView::forPage(this)->window();

    // The account window that opened this one stays open, so there is nothing to say.
    if (_isNewWindow)
    {
        LOG_INF("account window: closing a new window whose sign-in was cancelled");
        window->close();
        return;
    }

    const QString title = QObject::tr("Account not opened");
    const QString text =
        QObject::tr("The sign-in to %1 was cancelled, so the account was not opened.");
    const QString origin = _integratorOrigin.toString();

    showReason(window, title, text.arg(origin));
    if (window)
        window->close();
}

// A paste key that the user pressed in the view lets the pastes into the editor frame's document
// read the system clipboard for a short time (page script cannot send a key press that reaches
// native code):
void CloudAccountPage::allowPasteOnPasteKey(QObject * watched, QKeyEvent const & event) {
    QWebEngineView * const view = QWebEngineView::forPage(this);
    auto const widget = qobject_cast<QWidget *>(watched);
    if (!_bridge || view == nullptr || widget == nullptr || !view->isAncestorOf(widget)) {
        return;
    }
    bool const isPasteKey = event.matches(QKeySequence::Paste)
        || (event.keyCombination()
            == QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier, Qt::Key_V));
    if (!isPasteKey) {
        return;
    }
    if (COKitDocument * const document = ::DocumentData::loadedKitDocument(_document._appDocId)) {
        document->allowPlatformPaste();
    }
}

void CloudAccountPage::registerEmptyCoolPageScript()
{
    QWebEngineScript emptyCoolPage;
    emptyCoolPage.setSourceCode(
        QString::fromStdString(EditorFrameScripts::emptyCoolPageScript)
        + QString::fromStdString(EditorFrameScripts::serverEditorQtClassScript));
    emptyCoolPage.setInjectionPoint(QWebEngineScript::DocumentCreation);
    emptyCoolPage.setWorldId(QWebEngineScript::ApplicationWorld);
    emptyCoolPage.setRunsOnSubFrames(true);

    // It is the only script of the page, so clear() takes away an earlier copy.
    scripts().clear();
    scripts().insert(emptyCoolPage);
}

/// A window opened on a click, on the account's site or empty from a page there,
/// opens as an account window. Others with an address go to the system browser.
void CloudAccountPage::openNewWindow(QWebEngineNewWindowRequest& request)
{
    const QUrl requested = request.requestedUrl();
    const bool isEmpty = Uri::isEmptyAddress(requested.toString().toStdString());
    const bool isOtherSite = originOf(requested) != _integratorOrigin;
    if (!isEmpty && isOtherSite)
    {
        LOG_INF("account window: opening in the system browser");
        openInSystemBrowser(requested);
        return;
    }

    const bool isUserInitiated = request.isUserInitiated();
    if (!isUserInitiated && isEmpty)
    {
        LOG_WRN("account window: refused: a page opened an empty window without a click");
        return;
    }

    if (!isUserInitiated)
    {
        LOG_INF("account window: a window opened without a click goes to the system browser");
        openInSystemBrowser(requested);
        return;
    }

    LOG_INF("account window: opening a new account window, as a browser opens a tab");
    CloudAccountWindow* window = makeAccountWindow(_integratorOrigin, profile(), _accountId);
    window->page()->_isNewWindow = true;
    window->page()->_signIn.provider = _signIn.provider;
    // As in a browser, only a window that a page opened closes on window.close.
    connect(window->page(), &QWebEnginePage::windowCloseRequested, window, &QWidget::close);
    request.openIn(window->page());

    const QPointer<QWidget> opener = QWebEngineView::forPage(this)->window();
    const QString site = _integratorOrigin.toString();
    const auto sayNotOpened = [opener, site](const QString& text) {
        if (!opener)
            return;

        const QString title = QObject::tr("Window not opened");
        const QString message = text.arg(site);
        auto* box = new QMessageBox(QMessageBox::Warning, title, message, QMessageBox::Ok, opener);
        box->setTextFormat(Qt::PlainText);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    };

    // A new window has the origin of the frame that opened it until a page commits there. It
    // stays hidden until the page reports its origin, in a world its scripts cannot change.
    const QPointer<CloudAccountWindow> pending(window);
    const std::shared_ptr<const bool> isClosing = window->isClosing();
    const auto isChecked = std::make_shared<bool>(false);
    const QUrl editorOrigin = _frame.origin;
    const auto showIfOpenedBySite = [pending, isClosing, isEmpty, editorOrigin, sayNotOpened, isChecked](
                                        const QVariant& origin) {
        // Qt answers with no value while it destroys the page of a closed window.
        if (*isClosing || !pending)
        {
            LOG_DBG("account window: the new window closed before its origin was known");
            return;
        }

        // Only the first answer counts, at the commit or at the end of the load.
        if (std::exchange(*isChecked, true))
            return;

        // A window that only downloads shows its cover for the account's origin. A window that a
        // link opened has no opener and the origin "null", so no other frame can write into it.
        if (pending->page()->_isFirstLoadDownload)
        {
            const bool hasNoOpener = origin.toString() == QStringLiteral("null");
            const QUrl downloadOrigin = originOf(QUrl(origin.toString()));
            const bool isAccountSite = downloadOrigin == pending->page()->_integratorOrigin;
            if (!hasNoOpener && !isAccountSite)
            {
                LOG_WRN("account window: refused: another site's download window stays hidden");
                return;
            }

            // The view makes its page widget on load, over the cover.
            pending->show();
            if (pending->page()->_cover)
                pending->page()->_cover->raise();

            return;
        }

        // A window whose address failed to load shows an error page, whose origin is "null".
        const bool isErrorPage = !isEmpty && origin.toString() == QStringLiteral("null");
        if (!origin.isValid() || isErrorPage)
        {
            // The page can be going away with the window, so the close waits for the event loop.
            LOG_WRN("account window: refused: the new window's origin is not known");
            QTimer::singleShot(0, pending.data(), &QWidget::close);

            const QString text = QObject::tr("A page asked to open a window, but the request "
                                             "could not be confirmed as coming from %1.");
            sayNotOpened(text);
            return;
        }

        const QUrl openerOrigin = originOf(QUrl(origin.toString()));
        if (openerOrigin != pending->page()->_integratorOrigin)
        {
            LOG_WRN("account window: refused: a frame from another site filled a new window");

            // Qt can still post a download that points to the window's page,
            // so the page stays for a few seconds before the window closes.
            QTimer::singleShot(REFUSED_WINDOW_CLOSE_DELAY, pending.data(), &QWidget::close);

            QString text = QObject::tr("Content from another site, shown on %1, asked to open a "
                                       "window.");
            const bool isEditor = !editorOrigin.isEmpty() && openerOrigin == editorOrigin;
            if (isEditor)
                text = QObject::tr("The editor asked to open a window, which a document from %1 "
                                   "cannot open yet.");

            sayNotOpened(text);
            return;
        }

        pending->page()->_isShownEmpty = isEmpty;
        pending->show();
    };

    const QString originScript = QStringLiteral("self.origin");
    const auto checkOrigin = [pending, isClosing, isChecked, originScript, showIfOpenedBySite]() {
        if (*isChecked || *isClosing || !pending)
            return;

        pending->page()->runJavaScript(
            originScript, QWebEngineScript::ApplicationWorld, showIfOpenedBySite);
    };

    // The load ends only after every iframe, so the window shows once its document commits.
    const QString committedScript = QString::fromUtf8(COMMITTED_ORIGIN_SCRIPT);
    const auto showIfCommitted = [showIfOpenedBySite](const QVariant& origin) {
        if (!origin.toString().isEmpty())
            showIfOpenedBySite(origin);
    };

    const auto progress = std::make_shared<QMetaObject::Connection>();
    const auto checkCommitted = [pending, isClosing, isChecked, progress, committedScript, showIfCommitted]() {
        if (*isChecked || *isClosing || !pending)
        {
            QObject::disconnect(*progress);
            return;
        }

        pending->page()->runJavaScript(committedScript, QWebEngineScript::ApplicationWorld, showIfCommitted);
    };

    // An address can answer 204 and leave the empty document, with the opener's origin, in the
    // window, so the last check waits for the first load to end.
    if (!isEmpty)
    {
        *progress = connect(window->page(), &QWebEnginePage::loadProgress, window, checkCommitted);
        connect(window->page(), &QWebEnginePage::loadFinished, window, checkOrigin,
                Qt::SingleShotConnection);
        return;
    }

    checkOrigin();
}

/// Saves a page's download where the user picks. A new window that only downloads shows a
/// cover, and closes once the download completes or is cancelled.
void CloudAccountPage::handOverDownload(QWebEngineDownloadRequest* download)
{
    if (download->page() != this)
        return;

    if (!_isNewWindow || _firstPageLoaded)
    {
        saveDownload(download);
        return;
    }

    // The opener can close this window while the save dialog is open.
    const QPointer<CloudAccountPage> self(this);
    const QPointer<QWebEngineDownloadRequest> pending(download);

    // A window from window.open('') has no load of its own when the page writes into it.
    // It closes after the download only when nothing was written into it.
    if (_isShownEmpty)
    {
        // Qt answers with no value while it destroys the page.
        const auto closeIfBlank = [self, pending](const QVariant& isBlank) {
            if (!isBlank.toBool() || !self)
                return;

            LOG_INF("account window: closing the empty window after its download");
            self->_isFirstLoadDownload = true;
            self->closeAfterDownload(pending);
        };

        saveDownload(download);
        if (!self)
            return;

        const QString blankScript = QString::fromUtf8(BLANK_DOCUMENT_SCRIPT);
        runJavaScript(blankScript, QWebEngineScript::ApplicationWorld, closeIfBlank);
        return;
    }

    LOG_INF("account window: a new window's first load is a download, saving it");
    _isFirstLoadDownload = true;

    // The window would stay blank, so it says what it waits for, as on the Mac. The origin
    // check shows the window.
    showCover(QObject::tr("Downloading %1...").arg(downloadNameOf(download)));

    saveDownload(download);
    if (!self)
        return;

    closeAfterDownload(pending);
}

void CloudAccountPage::closeAfterDownload(const QPointer<QWebEngineDownloadRequest>& pending)
{
    const bool isUnderWay = pending &&
                            !pending->isFinished() &&
                            pending->state() == QWebEngineDownloadRequest::DownloadInProgress;
    if (!isUnderWay)
    {
        closeWindowLater();
        return;
    }

    if (_cover)
        _cover->findChild<QProgressBar*>()->show();

    // A shown window that failed keeps its "Download failed" box, and closes with it.
    const auto closeWhenOver = [this](QWebEngineDownloadRequest::DownloadState state) {
        const bool isSaved = state == QWebEngineDownloadRequest::DownloadCompleted;
        const bool isCancelled = state == QWebEngineDownloadRequest::DownloadCancelled;
        const bool isFailed = state == QWebEngineDownloadRequest::DownloadInterrupted;
        const bool isShown = QWebEngineView::forPage(this)->window()->isVisible();
        if (isSaved || isCancelled || (isFailed && !isShown))
            closeWindowLater();
    };

    connect(pending, &QWebEngineDownloadRequest::stateChanged, this, closeWhenOver);
}

/// The system save dialog asks where a page's download goes, before Qt takes it.
/// A page gets one dialog at a time, and none for a while after a cancel.
void CloudAccountPage::saveDownload(QWebEngineDownloadRequest* download)
{
    if (_saveDialogOpen)
    {
        LOG_WRN("account window: refused: a download while a save dialog is open");
        download->cancel();
        return;
    }

    if (!_downloadPause.hasExpired())
    {
        LOG_WRN("account window: refused: a download soon after a cancelled one");
        download->cancel();
        return;
    }

    const QString name = downloadNameOf(download);

    // The window can close and delete this page while the dialog is open.
    const QPointer<CloudAccountPage> self(this);
    const QPointer<QWidget> window = QWebEngineView::forPage(this)->window();
    const QPointer<QWebEngineDownloadRequest> pending(download);
    const QString suggested = QDir(profile()->downloadPath()).filePath(name);
    const QString dialogTitle = QObject::tr("Save File");
    const QPointer<QFileDialog> dialog = new QFileDialog(window, dialogTitle, suggested);
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setWindowModality(Qt::WindowModal);

    _saveDialogOpen = true;
    const int result = dialog->exec();
    const bool picked = dialog && result == QDialog::Accepted;
    const QString target = picked ? dialog->selectedFiles().value(0) : QString();

    if (dialog)
        dialog->deleteLater();

    if (self)
        _saveDialogOpen = false;

    if (!pending)
    {
        LOG_DBG("account window: a download went away while its save dialog was open");
        return;
    }

    if (target.isEmpty())
    {
        LOG_DBG("account window: the save dialog of a download was cancelled");
        pending->cancel();
        if (self)
            _downloadPause.setRemainingTime(DOWNLOAD_PAUSE_AFTER_CANCEL);

        return;
    }

    const QFileInfo targetFile(target);
    const QString savedName = targetFile.fileName();
    const auto warnIfFailed = [self, window, savedName](QWebEngineDownloadRequest::DownloadState state) {
        if (state != QWebEngineDownloadRequest::DownloadInterrupted)
            return;

        LOG_WRN("account window: a download failed");
        if (!window || !window->isVisible())
            return;

        const QString title = QObject::tr("Download failed");
        const QString text = QObject::tr("%1 could not be downloaded.").arg(savedName);
        auto* box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, window);
        box->setTextFormat(Qt::PlainText);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();

        // A window that only downloads closes when the "Download failed" box closes.
        if (self && self->_isFirstLoadDownload)
            QObject::connect(box, &QDialog::finished, self, &CloudAccountPage::closeWindowLater);
    };

    LOG_INF("account window: saving a download where the user picked");
    QObject::connect(pending, &QWebEngineDownloadRequest::stateChanged, pending, warnIfFailed);
    pending->setDownloadDirectory(targetFile.absolutePath());
    pending->setDownloadFileName(savedName);
    pending->accept();
}

/// Covers the view with text and a busy bar, which starts hidden.
void CloudAccountPage::showCover(const QString& text)
{
    QWebEngineView* view = QWebEngineView::forPage(this);
    if (!_cover)
    {
        // The text can hold a file name from a server.
        QLabel* label = new QLabel;
        label->setTextFormat(Qt::PlainText);
        QProgressBar* bar = new QProgressBar;
        bar->setRange(0, 0);
        bar->setTextVisible(false);
        bar->setFixedWidth(LOGIN_BAR_WIDTH);

        QSizePolicy keepSpace = bar->sizePolicy();
        keepSpace.setRetainSizeWhenHidden(true);
        bar->setSizePolicy(keepSpace);

        _cover = new QWidget(view);
        _cover->setAutoFillBackground(true);
        view->installEventFilter(this);

        QVBoxLayout* layout = new QVBoxLayout(_cover);
        layout->addStretch();
        layout->addWidget(label, 0, Qt::AlignHCenter);
        layout->addWidget(bar, 0, Qt::AlignHCenter);
        layout->addStretch();
    }

    _cover->findChild<QLabel*>()->setText(text);
    _cover->findChild<QProgressBar*>()->hide();
    _cover->setGeometry(view->rect());
    _cover->show();
}

void CloudAccountPage::closeWindowLater()
{
    QWidget* window = QWebEngineView::forPage(this)->window();
    QTimer::singleShot(0, window, &QWidget::close);
}

/// Returns true for a load of a second frame on the origin of CODA's open editor frame. Loads that
/// the editor frame starts do not count, and neither does a server on the integrator's origin.
bool CloudAccountPage::isSecondServerFrame(const QWebEngineUrlRequestInfo& info)
{
    const QUrl url = info.requestUrl();
    const bool isOnIntegratorOrigin = _frame.origin == _integratorOrigin;
    const bool isOnEditorOrigin = originOf(url) == _frame.origin;
    const bool isFromEditorFrame = originOf(info.initiator()) == _frame.origin;
    const bool isEditorFrame = url == _keptForm.url;
    if (isOnIntegratorOrigin || !isOnEditorOrigin || isFromEditorFrame || isEditorFrame)
        return false;

    return hasOpenDocument();
}

bool CloudAccountPage::opensInServerEditor(QUrl const & origin) const {
    return _serverEditorReasons.find(origin.toString()) != _serverEditorReasons.end();
}

void CloudAccountPage::keepForm(const QUrl& url, const QByteArray& form)
{
    _keptForm = { .url = url, .body = form };
    _editorChecksLeft = EDITOR_CHECKS;
    _editorCheck.start();
}

void CloudAccountPage::findEditorFrame()
{
    std::optional<QWebEngineFrame> frame = findFrame(mainFrame(), _keptForm.url);
    const QUrl editorOrigin = originOf(_keptForm.url);
    const bool isOnIntegratorOrigin = editorOrigin == _integratorOrigin;
    const bool hasOtherFrame = hasOtherFrameOn(mainFrame(), editorOrigin, _keptForm.url);
    // A COOL server on the integrator's origin shares it with the integrator's frames.
    // They can script the editor frame anyway, so they are not counted as second frames.
    const bool hasSecondFrame = !isOnIntegratorOrigin && hasOtherFrame;
    const bool isNotReady = !frame || hasSecondFrame; // The integrator can add the new iframe before it removes the old one.
    _editorChecksLeft--;
    const bool hasChecksLeft = _editorChecksLeft > 0;
    const bool keepLooking = isNotReady && hasChecksLeft;
    if (keepLooking)
        return;

    _editorCheck.stop();
    if (!frame)
    {
        LOG_WRN("account window: refused: no editor frame opened for the kept form");
        return;
    }

    if (hasSecondFrame)
    {
        LOG_WRN("account window: refused: CODA's page did not go in, as a second frame is on the "
                "editor frame's origin");

        const std::string title = QObject::tr("Document not opened").toStdString();
        const std::vector<std::string> paragraphs{
            QObject::tr("The page shows a second frame from the document's server, so the "
                        "document was not opened.").toStdString(),
        };

        const QString script = QString::fromStdString(FailurePage::script(title, paragraphs));
        frame->runJavaScript(script, QWebEngineScript::MainWorld);
        return;
    }

    putCodaPageIn(*frame);
}

std::optional<QByteArray> CloudAccountPage::receiveMessage(const QUrl& origin, const QString& kind,
                                                           const QByteArray& message)
{
    if (origin != _frame.origin)
    {
        LOG_WRN("account window: refused: a message for the editor frame's session came from "
                "another origin");
        return std::nullopt;
    }

    const bool isOverLimit = _frame.parts.size() + message.size() > MAX_MESSAGE_BYTES;
    if (isOverLimit)
    {
        LOG_WRN("account window: refused: a message from the editor frame is over "
                << MAX_MESSAGE_BYTES << " bytes, more than one JS string holds");
        _frame.parts.clear();
        return std::nullopt;
    }

    // A long message comes in parts, each but the last of the kind "part".
    if (kind == QStringLiteral("part"))
    {
        _frame.parts += message;
        return QByteArray();
    }

    const QString whole = QString::fromUtf8(_frame.parts + message);
    _frame.parts.clear();

    if (kind == QStringLiteral("cool"))
    {
        if (!EditorFrameMessages::isAllowed(whole.toStdString()))
            return QByteArray();

        // The box waits for the user, so it opens after the frame's request is answered.
        if (whole.startsWith(QStringLiteral("REMOTEUNSAVED ")))
        {
            const bool hasUploadPending = whole.endsWith(QStringLiteral("uploadpending=1"));
            const auto ask = [this, hasUploadPending] { askToSaveLocally(hasUploadPending); };

            QTimer::singleShot(0, this, ask);
            return QByteArray();
        }

        static const QString command = QStringLiteral("OPENSETTINGS");
        if (whole == command || whole.startsWith(command + QLatin1Char(' ')))
        {
            openSettingsDialog(whole.mid(command.size() + 1));
            return QByteArray();
        }

        const QVariant reply = _bridge->cool(whole);
        return reply.isValid() ? reply.toString().toUtf8() : QByteArray();
    }
    else if (kind == QStringLiteral("error"))
    {
        _bridge->error(whole);
        return QByteArray();
    }
    else if (kind == QStringLiteral("debug"))
    {
        _bridge->debug(whole);
        return QByteArray();
    }
    else if (kind == QStringLiteral("serverEditor")) {
        useServerEditor(whole);
        return QByteArray();
    }
    else
        return callBridge(kind, whole);
}

/// Tells the pages when the provider file of the account has another text than textBefore.
static void tellPagesIfProviderFileChanged(const AccountPresets& presets,
                                           const std::optional<std::string>& textBefore)
{
    if (presets.providerFileText() != textBefore)
        WebView::tellPagesProviderFilesChanged();
}

/// Removes the stored files of the account that the group of a settings list no longer names.
/// Answers the uris of the entries whose file the account does not hold yet, as a JSON array.
/// entriesJson is that group: a JSON array of objects with "uri" and "stamp".
static QByteArray applyAccountPresetList(const QString& accountId, const QString& list,
                                     const QString& group, const QString& entriesJson)
{
    QJsonArray wanted;
    if (std::optional<AccountPresets> presets = Application::getAccountPresets(accountId))
    {
        std::vector<AccountPresets::Listed> listed;
        for (const QJsonValue& value : QJsonDocument::fromJson(entriesJson.toUtf8()).array())
        {
            const QJsonObject entry = value.toObject();
            listed.push_back({ entry["uri"].toString().toStdString(),
                               entry["stamp"].toVariant().toString().toStdString() });
        }
        const std::optional<std::string> providerFileBefore = presets->providerFileText();
        presets->removeUnlisted(list.toStdString(), group.toStdString(), listed);
        tellPagesIfProviderFileChanged(*presets, providerFileBefore);
        for (const std::string& uri :
             presets->outdatedUris(list.toStdString(), group.toStdString(), listed))
            wanted.append(QString::fromStdString(uri));
    }
    return QJsonDocument(wanted).toJson(QJsonDocument::Compact);
}

/// Stores the part at offset of one file of a settings list for the account. Answers "true" or
/// "false".
static QByteArray storeAccountPresetPart(const QString& accountId, const QString& list,
                                         const QString& group, const QString& uri, double offset,
                                         const QString& base64Bytes)
{
    // The length of the base64 text of the largest file that is stored.
    constexpr qsizetype maxBase64Units = (AccountPresets::MaxFileBytes + 2) / 3 * 4;
    if (base64Bytes.size() > maxBase64Units || !(offset >= 0) ||
        offset > AccountPresets::MaxFileBytes)
        return QByteArrayLiteral("false");

    std::optional<AccountPresets> presets = Application::getAccountPresets(accountId);
    const bool stored =
        presets &&
        presets->storeFilePart(list.toStdString(), group.toStdString(), uri.toStdString(),
                               static_cast<std::size_t>(offset),
                               QByteArray::fromBase64(base64Bytes.toLatin1()).toStdString());
    return stored ? QByteArrayLiteral("true") : QByteArrayLiteral("false");
}

/// Stores the parts of one file of a settings list as that file, with its stamp. Answers "true"
/// or "false".
static QByteArray finishAccountPresetFile(const QString& accountId, const QString& list,
                                          const QString& group, const QString& uri,
                                          const QString& stamp)
{
    std::optional<AccountPresets> presets = Application::getAccountPresets(accountId);
    if (!presets)
        return QByteArrayLiteral("false");

    const std::optional<std::string> providerFileBefore = presets->providerFileText();
    const bool stored = presets->finishFile(list.toStdString(), group.toStdString(),
                                            uri.toStdString(), stamp.toStdString());
    tellPagesIfProviderFileChanged(*presets, providerFileBefore);
    return stored ? QByteArrayLiteral("true") : QByteArrayLiteral("false");
}

/// The page calls these Bridge methods by name, as the web channel gives them in CODA's own
/// window. The kind of the message names the method, and the message is its arguments in JSON.
std::optional<QByteArray> CloudAccountPage::callBridge(const QString& method,
                                                       const QString& argumentsJson)
{
    const QJsonArray arguments = QJsonDocument::fromJson(argumentsJson.toUtf8()).array();
    const QString first = arguments.at(0).toString();
    const QString second = arguments.at(1).toString();

    if (method == QStringLiteral("writeRemoteDocFile"))
        return _bridge->writeRemoteDocFile(first, second).toUtf8();
    else if (method == QStringLiteral("readLocalDocBytes"))
        return _bridge->readLocalDocBytes().toUtf8();
    else if (method == QStringLiteral("getAllPrefs"))
        return _bridge->getAllPrefs().toUtf8();
    else if (method == QStringLiteral("getBundledFile"))
        return readBundledFile(first);
    else if (method == QStringLiteral("setPref"))
    {
        _bridge->setPref(first, second);
        return QByteArray();
    }
    else if (method == QStringLiteral("saveCompleted"))
    {
        _bridge->saveCompleted();
        return QByteArray();
    }
    else if (method == QStringLiteral("applyAccountPresetList"))
        return applyAccountPresetList(_accountId, first, second, arguments.at(2).toString());
    else if (method == QStringLiteral("storeAccountPresetPart"))
        return storeAccountPresetPart(_accountId, first, second, arguments.at(2).toString(),
                                      arguments.at(3).toDouble(-1), arguments.at(4).toString());
    else if (method == QStringLiteral("finishAccountPresetFile"))
        return finishAccountPresetFile(_accountId, first, second, arguments.at(2).toString(),
                                       arguments.at(3).toString());

    LOG_WRN("account window: refused: a message from the editor frame has an unknown kind");
    return std::nullopt;
}

void CloudAccountPage::putCodaPageIn(QWebEngineFrame& frame)
{
    PagesBySession.erase(_frame.id);
    _frame = {
        .id = QUuid::createUuid().toString(QUuid::Id128),
        .origin = originOf(frame.url()),
        .parts = QByteArray(),
    };
    PagesBySession[_frame.id] = this;
    auto * window = dynamic_cast<CloudAccountWindow *>(QWebEngineView::forPage(this)->window());
    if (window) {
        window->hideNotice();
    }

    // The page keeps the access token, because it opens /cool/collab itself.
    auto remoteInfo = std::make_shared<coda::RemoteDocInfo>();
    remoteInfo->wopiSrc = QUrlQuery(_keptForm.url).queryItemValue("WOPISrc", QUrl::FullyDecoded);
    remoteInfo->coolServer = _frame.origin.toString();
    remoteInfo->coolPath = _keptForm.url.path();

    releaseParkedClose();
    closeSettingsDialog();
    _bridge.reset();
    _document = {
        ._fileURL = Poco::URI(), ///< Set on REMOTEDOC_WRITE, once the page has the document.
        ._fakeClientFd = fakeSocketSocket(),
        ._appDocId = coda::generateNewAppDocId(),
        ._remoteInfo = std::move(remoteInfo),
    };
    ::DocumentData::get(_document._appDocId).inEditorFrame = true;
    ::DocumentData::get(_document._appDocId).remoteOrigin = _frame.origin.toString().toStdString();
    QWebEngineView* view = QWebEngineView::forPage(this);
    _bridge = std::make_unique<Bridge>(nullptr, nullptr, _document, view);
    _bridge->setFrame(frame);
    LOG_INF("account window: the editor frame's session has appDocId " << _document._appDocId);

    // Key presses go to the view's focus proxy, which the view can replace:
    qApp->installEventFilter(this);

    QJsonObject config;
    config["formUrl"] = _keptForm.url.toString(QUrl::FullyEncoded);
    config["formOrigin"] = originOf(_keptForm.url).toString(QUrl::FullyEncoded);
    const std::string formUrl = _keptForm.url.toString(QUrl::FullyEncoded).toStdString();
    const std::string form = _keptForm.body.toStdString();
    const std::string accessToken = EditorFrameForm::accessToken(formUrl, form);
    const std::string accessTokenTtl = EditorFrameForm::accessTokenTtl(formUrl, form);
    config["accessToken"] = QString::fromStdString(accessToken);
    config["accessTokenTtl"] = QString::fromStdString(accessTokenTtl);
    config["base"] = COOLLOCAL_BUNDLED_URL;
    config["messageUrl"] = COOLLOCAL_MESSAGE_URL + "?session=" + _frame.id;

    QJsonObject settings;
    for (const auto& [name, value] : coda::pageSettings(/*forDocument=*/true))
        settings[QString::fromStdString(name)] = QString::fromStdString(value);
    if (CODAConfig::instance().startsInEditMode())
        settings["startreadonly"] = "false";
    config["settings"] = settings;

    const QByteArray configJson = QJsonDocument(config).toJson(QJsonDocument::Compact);
    const QString putPageIn = QString::fromUtf8(PUT_CODA_PAGE_IN_SCRIPT);
    const QString script = '(' + putPageIn + ")(" + QString::fromUtf8(configJson) + ", "
        + QString::fromStdString(EditorFrameScripts::clientDocumentLoadingRefusalScript) + ')';

    frame.runJavaScript(script, QWebEngineScript::MainWorld);
    LOG_DBG("account window: putting CODA's editor page into the editor frame");
}

void CloudAccountPage::useServerEditor(QString const & reason) {
    if (!EditorFrameScripts::isServerEditorReason(reason.toStdString())) {
        LOG_WRN("account window: refused: an unknown reason for the server's own editor");
        return;
    }
    // A document that the page switched to the server goes to the server's own editor without a
    // notice, and the next document from that server goes to CODA's page again:
    if (reason.toStdString() == EditorFrameScripts::switchReason) {
        LOG_INF(
            "account window: the editor frame's page switched its document to the server, so the "
            "frame shows the server's own editor");
    } else {
        LOG_INF(
            "account window: no client document loading (" << reason.toStdString()
            << "), so the frame shows the server's own editor");
        _serverEditorReasons[_frame.origin.toString()] = reason;
        showServerEditorNotice(_frame.origin, reason);
    }
    PagesBySession.erase(_frame.id);
    _frame.id.clear();
    releaseParkedClose();
    closeSettingsDialog();
    _bridge.reset();
    std::optional<QWebEngineFrame> frame = findFrame(mainFrame(), _keptForm.url);
    if (!frame) {
        LOG_WRN("account window: the editor frame for the server's own editor is gone");
        return;
    }

    _serverEditorUrl = _keptForm.url;
    _serverEditorUrl.setFragment(QString::fromStdString(EditorFrameScripts::serverEditorFragment));
    const QString url = _keptForm.url.toString(QUrl::FullyEncoded);
    const QString origin = originOf(_keptForm.url).toString(QUrl::FullyEncoded);
    const QString body = QString::fromLatin1(_keptForm.body);
    const QJsonArray arguments{ url, origin, body };
    QString list = QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact));
    list = list.mid(1, list.size() - 2);

    const QPointer<CloudAccountPage> self(this);
    const auto sayRefused = [self](const QVariant& isPosted) {
        if (!isPosted.isValid())
        {
            LOG_WRN("account window: the form was not posted: the script did not run in the frame");
            return;
        }

        if (isPosted.toBool() || !self)
            return;

        LOG_WRN("account window: the form was not posted: the frame is not on the "
                "editor's origin");

        const QString title = QObject::tr("Document not opened");
        const QString frameLeft = QObject::tr("The editor frame went to another site before the "
                                              "server's editor could start.");
        const QString notOpened = QObject::tr("The document from %1 was not opened.");
        const QString site = self->_integratorOrigin.toString();

        QWidget* window = QWebEngineView::forPage(self)->window();
        showReason(window, title, frameLeft + ' ' + notOpened.arg(site));
    };

    frame->runJavaScript(
        "(" + QString::fromStdString(EditorFrameScripts::serverEditorFormScript) + ")(" + list
            + ')',
        QWebEngineScript::MainWorld, sayRefused);
}

void CloudAccountPage::showServerEditorNotice(QUrl const & origin, QString const & reason) {
    auto * window = dynamic_cast<CloudAccountWindow *>(QWebEngineView::forPage(this)->window());
    if (!window) {
        return;
    }
    auto const originText = origin.toString().toStdString();
    if (Desktop::isServerEditorNoticeHidden(reason.toStdString(), originText)) {
        return;
    }
    auto const dontShowAgain = [reason = reason.toStdString(), originText] {
        Desktop::hideServerEditorNotice(reason, originText);
    };
    auto const server = origin.host();
    auto const app = QStringLiteral(APP_NAME);
    if (reason.toStdString() == EditorFrameScripts::disabledReason) {
        window->showNotice(
            QObject::tr("%1 does not allow editing in %2, so the document is open in the server's "
                        "own editor. To edit documents from %1 in %2, ask the server's "
                        "administrator to allow that (client_document_loading.enable in "
                        "coolwsd.xml).")
                .arg(server, app),
            dontShowAgain);
    } else if (reason.toStdString() == EditorFrameScripts::outdatedReason) {
        window->showNotice(
            QObject::tr("This version of %2 is too old to edit documents from %1, so the "
                        "document is open in the server's own editor. To edit documents from %1 "
                        "in %2, update your copy of %2.")
                .arg(server, app),
            dontShowAgain);
    } else {
        window->showNotice(
            QObject::tr("%1 runs a version of Collabora Office for Web that does not support "
                        "editing in %2, so the document is open in the server's own editor.")
                .arg(server, app),
            dontShowAgain);
    }
}

SettingsPage::SettingsPage(QObject* parent)
    : QWebEnginePage(Application::getProfile(), parent)
{
    const auto openInBrowser = [](QWebEngineNewWindowRequest& request) {
        openInSystemBrowser(request.requestedUrl());
    };
    connect(this, &QWebEnginePage::newWindowRequested, this, openInBrowser);

    QFile channelFile(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
    if (!channelFile.open(QIODevice::ReadOnly))
        LOG_ERR("settings dialog: cannot read the web channel's script");

    QWebEngineScript script;
    script.setName(QStringLiteral("codaSettingsBridge"));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    script.setSourceCode(QString::fromUtf8(channelFile.readAll())
                         + QString::fromUtf8(SETTINGS_BRIDGE_SCRIPT));
    scripts().insert(script);
}

QUrl SettingsPage::settingsPageUrl()
{
    return QUrl::fromLocalFile(
        QString::fromStdString(getBrowserDistDir() + "/adminIntegratorSettings.html"));
}

bool SettingsPage::acceptNavigationRequest(const QUrl& url, NavigationType type,
                                           bool /*isMainFrame*/)
{
    // Both paths are resolved first, so a file system link counts as the file it points to.
    const QString path = QFileInfo(url.toLocalFile()).canonicalFilePath();
    const QString ownPath = QFileInfo(settingsPageUrl().toLocalFile()).canonicalFilePath();
    if (url.isLocalFile() && !path.isEmpty() && path == ownPath)
        return true;

    if (type == NavigationTypeLinkClicked)
        openInSystemBrowser(url);
    else
        LOG_WRN("settings dialog: refused: a navigation to "
                << url.toString(QUrl::RemoveUserInfo | QUrl::RemoveQuery).toStdString());
    return false;
}

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , _view(new QWebEngineView(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowModality(Qt::WindowModal);
    setWindowTitle(QObject::tr("Options"));
    // The dialog starts within the work area of the screen that its parent is on.
    setMinimumSize(defaultWindowMinimumSize());
    resize(SETTINGS_DIALOG_SIZE.boundedTo(parent->screen()->availableGeometry().size()));

    auto* page = new SettingsPage(_view);
    page->setBackgroundColor(coda::themeBackgroundColor(coda::prefersDarkMode()));
    _view->setPage(page);
    WebView::followUIZoom(_view);

    auto* channel = new QWebChannel(page);
    _bridge = std::make_unique<Bridge>(channel, nullptr, _document, _view);
    _bridge->setAllowedCommands(SettingsPageMessages::isAllowed);
    channel->registerObject("bridge", _bridge.get());
    page->setWebChannel(channel);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(_view);
}

void CloudAccountPage::openSettingsDialog(const QString& section)
{
    if (_settingsDialog)
    {
        LOG_INF("account window: the Options dialog is open, raising it");
        _settingsDialog->raise();
        _settingsDialog->activateWindow();
        return;
    }

    auto* dialog = new SettingsDialog(QWebEngineView::forPage(this)->window());

    // The dialog closes later, because the page's call into the bridge is still running.
    // After a save, SYNCSETTINGS gives the frame's page the settings without the secrets.
    // The page is told of the save on the same path after them, so it acts on the server's reply.
    dialog->bridge()->setOnSettingsClosed(
        [page = QPointer<CloudAccountPage>(this), dialog](bool saved, const std::string& aiChange) {
            QTimer::singleShot(0, dialog, [page, dialog, saved, aiChange]() {
                if (saved && page && page->_bridge)
                {
                    page->_bridge->cool(QStringLiteral("SYNCSETTINGS"));
                    const std::string notice = "settingssaved: " + aiChange;
                    page->_bridge->send2JS(std::vector<char>(notice.begin(), notice.end()));
                }
                dialog->close();
            });
        });

    Poco::URI url(SettingsPage::settingsPageUrl().toString(QUrl::FullyEncoded).toStdString());
    url.addQueryParameter("ui_theme", coda::prefersDarkMode() ? "dark" : "light");
    url.addQueryParameter("lang", getUILanguage());
    url.addQueryParameter("show_left_nav", "true");
    url.addQueryParameter("editor_frame", "true");
    if (!section.isEmpty())
        url.addQueryParameter("scroll_target", section.toStdString());
    for (const auto& [item, json] : _bridge->engineSettings())
        url.addQueryParameter(item.toStdString(), json.toStdString());

    LOG_INF("account window: opening the Options dialog");
    _settingsDialog = dialog;
    dialog->view()->load(QUrl(QString::fromStdString(url.toString())));
    dialog->show();
    dialog->view()->setFocus();
}

void CloudAccountPage::closeSettingsDialog()
{
    if (_settingsDialog)
        _settingsDialog->close();
}
}

namespace coda
{

void receiveEditorFrameMessage(QWebEngineUrlRequestJob* job, const QString& session,
                               const QString& kind, const QByteArray& message)
{
    const auto page = PagesBySession.find(session);
    if (page == PagesBySession.end())
    {
        LOG_WRN("account window: refused: a message names no open editor frame session");
        answer(job, QByteArray());
        return;
    }

    const std::optional<QByteArray> reply =
        page->second->receiveMessage(job->initiator(), kind, message);
    answer(job, reply.value_or(QByteArray()));
}

bool closeAccountWindows(const QString& accountId)
{
    std::vector<CloudAccountWindow*> windows;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        auto* window = dynamic_cast<CloudAccountWindow*>(widget);
        if (!window || !window->page())
            continue;

        if (window->page()->accountId() == accountId)
            windows.push_back(window);
    }

    const auto isBusy = [](CloudAccountWindow* window) {
        CloudAccountPage* page = window->page();
        return page->showsDocument() || page->hasUnsavedWork();
    };

    if (std::any_of(windows.begin(), windows.end(), isBusy))
        return false;

    for (CloudAccountWindow* window : windows)
        window->close();

    return true;
}

void openRemoteFile(const QString& serverUrl, QWidget* /*parent*/, QWebEngineProfile* /*profile*/,
                    QWebEngineProfile* pickerProfile, const QString& accountId)
{
    CloudAccountWindow* window = makeAccountWindow(QUrl(serverUrl), pickerProfile, accountId);
    window->page()->open(QUrl(serverUrl));
    window->show();
}

} // namespace coda

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
