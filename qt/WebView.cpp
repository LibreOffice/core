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

#include "WebView.hpp"
#include "InsertableFiles.hpp"
#include "PortalFileTransfer.hpp"
#include "StandaloneWindow.hpp"
#include "TabbedWindow.hpp"
#include "TabManager.hpp"
#include "WindowUtils.hpp"
#include "ScreenInhibitor.hpp"


#include <qt/bridge.hpp>
#include <qt/CODocumentBroker.hpp>
#include <common/CODAConfig.hpp>
#include <common/FileExtensions.hpp>
#include <qt/DBusService.hpp>
#include <common/DraftStore.hpp>
#include <net/FakeSocket.hpp>
#include <wsd/DocumentBroker.hpp>
#include <common/LangUtil.hpp>
#include <common/Log.hpp>
#include <common/MobileApp.hpp>
#include <common/RecoveredDocuments.hpp>
#include <common/UserTemplates.hpp>
#include <qt/qt.hpp>

#include <o3tl/unreachable.hxx>

#include <Poco/Path.h>
#include <Poco/URI.h>

#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QGuiApplication>
#include <QMainWindow>
#include <QObject>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>
#include <common/SettingsStorage.hpp>
#include <QWebChannel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QWebEngineFullScreenRequest>
#include <QTimer>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebSocket>

#include <algorithm>
#include <memory>
#include <utility>

std::vector<WebView*> WebView::s_instances;
std::vector<QPointer<QWebEngineView>> WebView::s_zoomFollowers;

namespace
{
class LoggingWebEnginePage: public QWebEnginePage {
public:
    using QWebEnginePage::QWebEnginePage;

private:
#if ENABLE_DEBUG
    void javaScriptConsoleMessage(
        JavaScriptConsoleMessageLevel level, QString const & message, int lineNumber,
        QString const & sourceID) override
    {
        char const * tag;
        switch (level) {
        case InfoMessageLevel:
            tag = "info";
            break;
        case WarningMessageLevel:
            tag = "warn";
            break;
        case ErrorMessageLevel:
            tag = "error";
            break;
        default:
            O3TL_UNREACHABLE;
        }
        LOG_TRC(
            "JS console [" << tag << "] " << sourceID.toStdString() << ":" << lineNumber << ": "
            << message.toStdString());
    }
#endif
};

} // namespace

std::string getUILanguage()
{
    const char* envVars[] = {"LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE"};
    std::string lang;

    // 1. Check environment variables in precedence order
    for (const char* var : envVars) {
        const char* val = std::getenv(var);
        if (val && *val) {
            lang = val;
            if (std::string(var) == "LANGUAGE") {
                // LANGUAGE can be a colon-separated list, take the first
                std::size_t pos = lang.find(':');
                if (pos != std::string::npos)
                    lang = lang.substr(0, pos);
            }
            break;
        }
    }

    // 2. Replace '_' with '-'
    for (char& c : lang)
        if (c == '_')
            c = '-';

    // 3. Take the modifier off (e.g. "@valencia" of "ca-ES.UTF-8@valencia")
    std::string modifier;
    if (std::size_t at = lang.find('@'); at != std::string::npos)
    {
        modifier = lang.substr(at + 1);
        lang.erase(at);
    }

    // 4. Strip encoding suffix (e.g. ".UTF-8", ".ISO8859-2")
    if (std::size_t dot = lang.find('.'); dot != std::string::npos)
        lang.erase(dot);

    // 5. Now check for empty or C/POSIX-like locales
    if (lang.empty() || lang == "C" || lang == "POSIX")
        lang = "en-US";

    // 6. The valencia modifier selects Valencian, which the UI language names ca-valencia
    if (modifier == "valencia" && (lang == "ca" || lang.starts_with("ca-")))
        lang = "ca-valencia";

    return lang;
}

namespace
{

/// Resolve the template to copy.  pbUsedRequestedTemplate, when given, says
/// whether the returned path is the requested template rather than the blank
/// document this falls back to.
Poco::Path getTemplatePath(const std::string& templateType, const std::string& templatePath,
                           bool* pbUsedRequestedTemplate = nullptr)
{
    if (pbUsedRequestedTemplate)
        *pbUsedRequestedTemplate = false;

    Poco::Path resolvedPath;

    if (!templatePath.empty())
    {
        if (templatePath.starts_with("/"))
        {
            // Absolute path - use directly
            resolvedPath = Poco::Path(templatePath);
        }
        else
        {
            // Relative path - resolve against the browser web assets
            resolvedPath = Poco::Path(getBrowserDistDir());
            resolvedPath.append(templatePath);
        }
    }

    // Check if resolved path exists, otherwise fall back to default
    if (templatePath.empty() || !QFileInfo(QString::fromStdString(resolvedPath.toString())).exists())
    {
        // Map template type to template filename
        std::string templateFileName = "TextDocument.odt"; // default fallback
        if (templateType == "impress")
            templateFileName = "Presentation.odp";
        else if (templateType == "writer")
            templateFileName = "TextDocument.odt";
        else if (templateType == "calc")
            templateFileName = "Spreadsheet.ods";
        else if (templateType == "draw")
            templateFileName = "Drawing.odg";

        Poco::Path defaultPath(getBrowserDistDir());
        defaultPath.append("templates");
        defaultPath.append(templateFileName);
        return defaultPath;
    }

    if (pbUsedRequestedTemplate)
        *pbUsedRequestedTemplate = true;
    return resolvedPath;
}

std::pair<QString, QString> getDocumentNameInfo(const std::string& templateType,
                                                const std::string& baseName)
{
    QString docNamePrefix;
    QString extension;

    if (templateType == "impress")
    {
        docNamePrefix = QObject::tr("Presentation");
        extension = "odp";
    }
    else if (templateType == "writer")
    {
        docNamePrefix = QObject::tr("Text Document");
        extension = "odt";
    }
    else if (templateType == "calc")
    {
        docNamePrefix = QObject::tr("Spreadsheet");
        extension = "ods";
    }
    else if (templateType == "draw")
    {
        docNamePrefix = QObject::tr("Drawing");
        extension = "odg";
    }
    else
    {
        // Default fallback
        docNamePrefix = QObject::tr("Text Document");
        extension = "odt";
    }

    // if we received an explicit basename in the `newdoc` message use that.
    if (!baseName.empty())
        docNamePrefix = QString::fromStdString(baseName);

    return {docNamePrefix, extension};
}

// A window that the document view opened with window.open, such as the slideshow or the presenter
// console, lives in a StandaloneWindow.
StandaloneWindow* standaloneWindowOf(const WebView* view)
{
    return view ? static_cast<StandaloneWindow*>(view->mainWindow()) : nullptr;
}
} // namespace

void CODAWebEngineView::connectScreenChanges()
{
    if (!_screenAdded)
        _screenAdded = QObject::connect(qApp, &QGuiApplication::screenAdded,
                         [this]() {
                            arrangePresentationWindows();
                         });
    if (!_screenRemoved)
        _screenRemoved = QObject::connect(qApp, &QGuiApplication::screenRemoved,
                         [this]() {
                            arrangePresentationWindows();
                         });
}

void CODAWebEngineView::arrangePresentationWindows()
{
    StandaloneWindow* presenterFSWindow = standaloneWindowOf(_presentationView);
    if (!presenterFSWindow)
        return;

    QScreen* laptopScreen = QGuiApplication::primaryScreen();

    /* what we really want to happen by default is for the presenter
     * console to appear on the laptop screen and the presentation
     * on an external monitor. For now we'll assume the presentation
     * is already on the laptopScreen, which is nearly always the laptop,
     * and put the presenter console on the next available screen just
     * to test that we can put it somewhere else at all */
    QScreen* externalScreen = nullptr;
    QList<QScreen*> screens = QApplication::screens();
    for (QScreen* screen : screens)
    {
        if (screen != laptopScreen)
        {
            externalScreen = screen;
            break;
        }
    }

    QScreen* presenterScreen = externalScreen ? externalScreen : laptopScreen;
    presenterFSWindow->showFullScreenOnScreen(presenterScreen);

    StandaloneWindow* consoleWindow = standaloneWindowOf(_presenterConsole);
    if (consoleWindow)
    {
        if (externalScreen)
        {
            consoleWindow->showFullScreenOnScreen(laptopScreen);
        }
        else
        {
            // One screen: the console floats on top of the full screen
            // presentation. Give it most of the work area, but leave a margin
            // so the presentation stays visible around the edges and the user
            // can see it is running underneath. An arbitrary small default
            // size left it too small to use.
            // showNormal() first to leave any earlier full screen state (set
            // when an external monitor was present), so the resize and move
            // below act on the normal-state geometry rather than being
            // discarded when the window is restored out of full screen.
            consoleWindow->showNormal();
            const QRect area = laptopScreen->availableGeometry();
            const QSize size(area.width() * 17 / 20, area.height() * 17 / 20);
            consoleWindow->resize(size);
            consoleWindow->move(area.center() - QPoint(size.width() / 2, size.height() / 2));
        }
    }
}

namespace
{

// The file: URL of a local path, in the form the kit parses.
QString fileUri(const QString& path)
{
    return QString::fromStdString(Poco::URI(Poco::Path(path.toStdString())).toString());
}

// Collect the local filesystem paths of any files dragged in from the OS.
QStringList droppedLocalFiles(const QMimeData* mimeData)
{
    QStringList files;
    if (!mimeData || !mimeData->hasUrls())
        return files;

    for (const QUrl& url : mimeData->urls())
    {
        if (url.isLocalFile())
            files << url.toLocalFile();
    }
    return files;
}

bool hasOnlyInsertableFiles(const QStringList& files)
{
    return !files.isEmpty() && std::all_of(files.begin(), files.end(), isInsertableFileName);
}

bool hasDroppableFiles(const QMimeData* mimeData)
{
    if (hasPortalFileTransfer(mimeData))
        return true;

    if (!mimeData || !mimeData->hasUrls())
        return false;

    for (const QUrl& url : mimeData->urls())
    {
        if (url.isLocalFile())
            return true;
    }
    return false;
}

QStringList hostDisplayUris(const QStringList& portalFiles, const QMimeData* mimeData)
{
    if (!mimeData || !mimeData->hasUrls())
        return {};

    QHash<QString, QString> hostUriByName;
    for (const QUrl& url : mimeData->urls())
    {
        if (!url.isLocalFile())
            continue;
        const QString hostPath = url.toLocalFile();
        hostUriByName.insert(QFileInfo(hostPath).fileName(), fileUri(hostPath));
    }

    QStringList displayUris;
    displayUris.reserve(portalFiles.size());
    for (const QString& file : portalFiles)
        displayUris << hostUriByName.value(QFileInfo(file).fileName());

    return displayUris;
}

// Hands the native preference set to the page before any of its own scripts
// run. The WebChannel bridge only comes up once the page is loading, which is
// after it has composed its load message, so preferences that have to travel
// with that message cannot wait for the bridge to answer getAllPrefs().
void seedPrefs(QWebEnginePage* page)
{
    const QByteArray prefs =
        QByteArray::fromStdString(Application::getPrefs().serialize());

    // Parse before embedding: the page gets this as source code, so anything
    // malformed would be a syntax error in a script the page cannot report.
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(prefs, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
    {
        LOG_WRN("Not seeding the preferences into the page: "
                << error.errorString().toStdString());
        return;
    }

    LOG_TRC("Seeding " << doc.object().size() << " preferences into the page");

    QWebEngineScript script;
    script.setName(QStringLiteral("codaPrefs"));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    script.setSourceCode(QStringLiteral("window.codaPrefs = %1;")
                             .arg(QString::fromUtf8(doc.toJson(QJsonDocument::Compact))));
    page->scripts().insert(script);
}

} // namespace

void CODAWebEngineView::setDropFeedbackVisible(bool bVisible)
{
    // The toggles are registered by the page once its scripts have loaded, so
    // guard against an early drag before they exist.
    const char* method = bVisible ? "showDropOverlay" : "hideDropOverlay";
    const QString script = QStringLiteral(
                               "window.app && window.app.%1 && window.app.%1();")
                               .arg(QLatin1String(method));
    page()->runJavaScript(script);
}

// Decided from the names in the drag, without a portal call, so enter, move and drop agree.
// Any other drop opens the files.
bool CODAWebEngineView::dropInsertsIntoDocument(const QMimeData* mimeData) const
{
    return _owner && _owner->showsLocalDocument()
           && hasOnlyInsertableFiles(droppedLocalFiles(mimeData));
}

QJsonObject CODAWebEngineView::templateFileToJson(const QString& path)
{
    const QFileInfo fileInfo(path);
    QJsonObject result;
    result["path"] = fileInfo.absoluteFilePath();
    result["fileName"] = fileInfo.fileName();
    result["type"] = QString::fromStdString(
        UserTemplates::documentTypeOfFile(fileInfo.fileName().toStdString()));
    result["size"] = static_cast<double>(fileInfo.size());
    return result;
}

void CODAWebEngineView::dragEnterEvent(QDragEnterEvent* event)
{
    // Drags started inside the web content have a non-null source.
    // Let the base class handle those, only intercept genuine OS file drops.
    if (event->source())
    {
        QWebEngineView::dragEnterEvent(event);
        return;
    }

    if (_templateDropTarget && hasDroppableFiles(event->mimeData()))
    {
        event->acceptProposedAction();
        return;
    }

    if (dropInsertsIntoDocument(event->mimeData()))
    {
        event->acceptProposedAction();
        return;
    }

    if (hasDroppableFiles(event->mimeData()))
    {
        event->acceptProposedAction();
        setDropFeedbackVisible(true);
    }
}

void CODAWebEngineView::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->source())
    {
        QWebEngineView::dragMoveEvent(event);
        return;
    }

    if (_templateDropTarget && hasDroppableFiles(event->mimeData()))
    {
        event->acceptProposedAction();
        return;
    }

    if (dropInsertsIntoDocument(event->mimeData()) || hasDroppableFiles(event->mimeData()))
        event->acceptProposedAction();
}

void CODAWebEngineView::dragLeaveEvent(QDragLeaveEvent* event)
{
    setDropFeedbackVisible(false);
    QWebEngineView::dragLeaveEvent(event);
}

void CODAWebEngineView::dropEvent(QDropEvent* event)
{
    if (event->source())
    {
        QWebEngineView::dropEvent(event);
        return;
    }

    // The first dropped file goes to the drop zone of the page, which adds it as a template.
    if (_templateDropTarget)
    {
        QStringList files = filesFromPortalTransfer(event->mimeData());
        if (files.isEmpty())
            files = droppedLocalFiles(event->mimeData());
        if (!files.isEmpty())
        {
            event->acceptProposedAction();
            const QByteArray file =
                QJsonDocument(templateFileToJson(files.first())).toJson(QJsonDocument::Compact);
            page()->runJavaScript(
                QStringLiteral("window.app?.map?.backstageView?.onTemplateFileDropped(%1);")
                    .arg(QString::fromUtf8(file)));
            return;
        }
    }

    setDropFeedbackVisible(false);

    const QMimeData* mimeData = event->mimeData();

    if (dropInsertsIntoDocument(mimeData))
    {
        event->acceptProposedAction();
        insertDroppedFiles(event);
        return;
    }

    const QStringList portalFiles = filesFromPortalTransfer(mimeData);
    if (!portalFiles.isEmpty())
    {
        event->acceptProposedAction();
        coda::openFiles(portalFiles, hostDisplayUris(portalFiles, mimeData));
        return;
    }

    const QStringList files = droppedLocalFiles(mimeData);
    if (!files.isEmpty())
    {
        event->acceptProposedAction();
        coda::openFiles(files);
    }
}

// Gives the page the files as a text/uri-list with the drop point, and the page sends them to
// the kit. Under the flatpak the portal paths go in place of the host paths. The kit warns
// about a file it cannot read.
void CODAWebEngineView::insertDroppedFiles(QDropEvent* event)
{
    const QMimeData* mimeData = event->mimeData();
    QStringList files = filesFromPortalTransfer(mimeData);
    if (files.isEmpty())
        files = droppedLocalFiles(mimeData);
    if (files.isEmpty())
        return;

    QStringList uris;
    uris.reserve(files.size());
    for (const QString& file : files)
        uris << fileUri(file);

    // Base64 keeps the list out of the script's quoting.
    const QString list = QString::fromLatin1(uris.join(QStringLiteral("\r\n")).toUtf8().toBase64());
    // The page wants the point in physical pixels relative to the view.
    const QPointF point = event->position() * devicePixelRatioF();
    page()->runJavaScript(QStringLiteral("window.app && app.map && app.map._docLayer && "
                                         "app.map._docLayer.insertDroppedFiles(%1, %2, '%3');")
                              .arg(point.x())
                              .arg(point.y())
                              .arg(list));
}

QWebEngineView* CODAWebEngineView::createWindow(QWebEnginePage::WebWindowType /*type*/)
{
    // A window.open from the page. The slideshow and the presenter console each
    // open their own top-level window, naming its role in the URL fragment they
    // pass to window.open. The original document view is never touched, so its
    // content stays live.
    WebView* child = new WebView(Application::getProfile(), false);
    // The standalone window owns the child WebView and deletes it on close.
    StandaloneWindow* childWindow = StandaloneWindow::wrap(child);

    QWebEngineView* childView = child->webEngineView();
    QWebEnginePage* page = childView->page();
    // Just connect the signal because the title is not yet loaded.
    QObject::connect(page, &QWebEnginePage::titleChanged, childWindow, &QWidget::setWindowTitle);
    QObject::connect(page, &QWebEnginePage::windowCloseRequested, page,
                     [child]() {
                         // StandaloneWindow::closeEvent deletes the WebView and with it the
                         // page emitting this signal, so the close runs from the event loop
                         // instead, once the emission has finished.
                         if (QMainWindow* window = child->mainWindow())
                             QTimer::singleShot(0, window, [window]() { window->close(); });
                     });

    childWindow->setCloseCallback(
                     [this, child]() {
                         if (_presenterConsole == child)
                             _presenterConsole = nullptr;
                         if (_presentationView == child)
                             _presentationView = nullptr;
                     });

    // The window opens at a URL whose fragment names its role. Read it once the
    // requested URL is known and place the window on the right screen.
    QObject::connect(page, &QWebEnginePage::urlChanged, page,
                     [this, child](const QUrl& url) {
                         claimChildWindow(child, url);
                     });

    return childView;
}

void CODAWebEngineView::claimChildWindow(WebView* child, const QUrl& url)
{
    // The fragment values are set where window.open is called, in
    // browser/src/slideshow/SlideShowPresenter.ts and PresenterConsole.js.
    const QString role = url.fragment();
    if (role == "coda-presentation")
    {
        if (_presentationView == child)
            return;
        _presentationView = child;
        // Child of the slideshow window's view, so the inhibit ends when that window closes.
        new ScreenInhibitor(QStringLiteral("Presenting a slideshow"), child);
        connectScreenChanges();
    }
    else if (role == "coda-console")
    {
        if (_presenterConsole == child)
            return;
        _presenterConsole = child;
    }
    else if (role == "coda-dialog-close")
    {
        // A fragment-only navigation the dialog page uses to ask the shell to close its own
        // window, so teardown takes the same path a click on the title-bar close button does.
        QMainWindow* dialogWindow = child->mainWindow();
        QTimer::singleShot(0, dialogWindow, [dialogWindow]() { dialogWindow->close(); });
        return;
    }
    else if (role == "coda-dialog" || role == "coda-dialog-modal")
    {
        QMainWindow* dialogWindow = child->mainWindow();
        // This can run again for the same window once its URL is already known, so a property
        // on the window keeps the claim to a single run.
        if (dialogWindow->property("codaDialogClaimed").toBool())
            return;
        dialogWindow->setProperty("codaDialogClaimed", true);

        // Each dialog open creates a fresh window, unlike the document window, which lives for
        // the whole session. Without this, one hidden window per dialog ever opened builds up.
        dialogWindow->setAttribute(Qt::WA_DeleteOnClose);

        _dialogWindows.append(dialogWindow);

        QWidget* documentWindow = window();
        dialogWindow->setParent(documentWindow, Qt::Dialog);
        if (role == "coda-dialog-modal")
            dialogWindow->setWindowModality(Qt::WindowModal);

        QWebEnginePage* childPage = child->webEngineView()->page();

        // The page requests the size that fits its content; the window is shown for the first
        // time centered over the document window at that size. That size is also the smallest
        // the window can be, so the whole dialog stays visible wherever the user drags the
        // frame, and a window dragged larger hands the extra room to the dialog.
        QObject::connect(childPage, &QWebEnginePage::geometryChangeRequested, dialogWindow,
                         [dialogWindow, documentWindow](const QRect& geometry)
                         {
                             dialogWindow->setMinimumSize(geometry.size());
                             if (!dialogWindow->isVisible())
                             {
                                 dialogWindow->resize(geometry.size());
                                 const QRect parentGeometry = documentWindow->frameGeometry();
                                 dialogWindow->move(
                                     parentGeometry.center()
                                     - QPoint(geometry.width() / 2, geometry.height() / 2));
                                 dialogWindow->show();
                             }
                         });
        return;
    }
    else
    {
        // An empty fragment is the bare about:blank the window briefly reports
        // before the role URL arrives, so only a non-empty value is a genuine
        // mismatch between these names and the ones the page passes to
        // window.open.
        if (!role.isEmpty())
            LOG_WRN("Unclaimed child window, unexpected role fragment '" << role.toStdString() << "'");
        return;
    }

    arrangePresentationWindows();
}

void CODAWebEngineView::exchangeMonitors()
{
    StandaloneWindow* presenterFSWindow = standaloneWindowOf(_presentationView);
    if (!presenterFSWindow)
        return;

    QList<QScreen*> screens = QApplication::screens();
    if (screens.size() < 2)
        return;

    StandaloneWindow* consoleWindow = standaloneWindowOf(_presenterConsole);

    size_t origConsoleScreen = 0;
    size_t origPresentationScreen = 0;
    for (size_t i = 0; i < static_cast<size_t>(screens.size()); ++i)
    {
        if (consoleWindow && screens[i] == consoleWindow->screen())
            origConsoleScreen = i;
        if (screens[i] == presenterFSWindow->screen())
            origPresentationScreen = i;
    }

    size_t newPresentationScreen = origPresentationScreen;
    size_t newConsoleScreen = origConsoleScreen;

    if (consoleWindow)
    {
        // Rotate the console screen and rotate the presentation screen
        // every time the console catches up to it for the case there
        // are more than two screens. Typically there's just two screens
        // and they just swap.
        newConsoleScreen = (origConsoleScreen + 1) % screens.size();
        if (newConsoleScreen == newPresentationScreen)
            newPresentationScreen = (newPresentationScreen + 1) % screens.size();
    }
    else
    {
        newPresentationScreen = (newPresentationScreen + 1) % screens.size();
    }

    presenterFSWindow->showFullScreenOnScreen(screens[newPresentationScreen]);
    if (consoleWindow)
        consoleWindow->showFullScreenOnScreen(screens[newConsoleScreen]);
}

void CODAWebEngineView::endPresentation()
{
    // These windows outlive the document view, and their close handlers refer
    // back to this view, so clear the members before closing them.
    WebView* presentationView = _presentationView;
    WebView* presenterConsole = _presenterConsole;
    _presentationView = nullptr;
    _presenterConsole = nullptr;
    if (presentationView && presentationView->mainWindow())
        presentationView->mainWindow()->close();
    if (presenterConsole && presenterConsole->mainWindow())
        presenterConsole->mainWindow()->close();
}

CODAWebEngineView::~CODAWebEngineView()
{
    if (_screenAdded)
        QObject::disconnect(_screenAdded);
    if (_screenRemoved)
        QObject::disconnect(_screenRemoved);

    endPresentation();

    // A popped-out dialog window is a top-level window of its own, so it does not go away with
    // the document view. Closing it here, while the document's page is still alive, lets the
    // dialog report the close to the document.
    for (const QPointer<QMainWindow>& dialogWindow : _dialogWindows)
        if (dialogWindow)
            dialogWindow->close();
}

WebView::WebView(QWebEngineProfile* profile, bool isWelcome)
    : QObject(nullptr)
    , _mainWindow(nullptr)
    , _profile(profile)
    , _viewDiscarded(false)
    , _isWelcome(isWelcome)
    , _bridge(nullptr)
{
    createWebEngineView();
    s_instances.push_back(this);
}

void WebView::createWebEngineView()
{
    _viewLiveSince.start();
    _webView = std::make_unique<CODAWebEngineView>(nullptr);
    _webView->setMainWindow(_mainWindow);
    _webView->setOwner(this);

    QWebEnginePage* page = new LoggingWebEnginePage(_profile, _webView.get());
    _webView->setPage(page);
    page->setBackgroundColor(coda::themeBackgroundColor(coda::prefersDarkMode()));

    seedPrefs(page);

    page->settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
    // JS-driven clipboard access is off by default in QtWebEngine - enable it so
    // copy/paste buttons (e.g. the AI chat sidebar's "Copy to clipboard") work.
    page->settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    page->settings()->setAttribute(QWebEngineSettings::JavascriptCanPaste, true);
    // cool.html is loaded over file://; without this, JS fetch() to https:// is
    // blocked (Zotero queries api.zotero.org directly from the page; the
    // COOL server's /cool/collab/avatar endpoint is fetched for user avatars).
    page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    // Our own browser, so let slide-show video start with sound on slide
    // entry, without a click.
    page->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);

    QObject::connect(page, &QWebEnginePage::fullScreenRequested,
                     [this](QWebEngineFullScreenRequest request)
                     {
                         if (!_mainWindow)
                         {
                             request.reject();
                             return;
                         }
                         if (request.toggleOn())
                             _mainWindow->showFullScreen();
                         else
                             _mainWindow->showNormal();
                         request.accept();
                     });

    // The web engine process that renders this view died. The view is now blank and the
    // JavaScript that drove it is gone. A view opened by window.open, the slideshow and
    // the presenter console, has no bridge of its own and nothing to release.
    QObject::connect(page, &QWebEnginePage::renderProcessTerminated,
                     [this](QWebEnginePage::RenderProcessTerminationStatus status, int exitCode)
                     {
                         LOG_WRN("the renderer died for appDocId "
                                 << _document._appDocId << ", client fd "
                                 << _document._fakeClientFd << ", termination status "
                                 << static_cast<int>(status) << ", exit code " << exitCode);
                         if (!_bridge)
                             return;

                         _bridge->detachFromView();
                         // The page that placed the embedded views is gone.
                         closeEmbeddedWelcome();

                         // The new page cannot tell whether the draft was changed before,
                         // and its changes may already be only in its file, so closing it
                         // asks as for a recovered draft.
                         if (isDraft())
                             _draftRecovered = true;

                         // Load the page again, which gives the view a fresh renderer.
                         // The document keeps its appDocId, so the new connection rejoins
                         // the document still loaded in the engine, with any unsaved
                         // changes. The load waits for the event loop, so it runs after
                         // this handler returns.
                         QPointer<QWebEngineView> view(_webView.get());
                         QTimer::singleShot(0, this,
                                            [this, view]
                                            {
                                                if (view)
                                                    view->load(pageUrl());
                                            });
                     });

    // Set the zoom factor before any page loads, so the window opens at the
    // stored zoom instead of visibly rescaling.
    followUIZoom(_webView.get());
}

WebView::~WebView() {
    closeEmbeddedWelcome();
    std::erase(s_instances, this);
    recoveredDocumentClosed();

    // The secondary views of the document go with the first, which owns the document.
    for (const QPointer<QMainWindow>& window : _secondaryViewWindows)
        if (window)
            window->close();

    // A discarded view has no bridge, and the document it left loaded is nobody else's
    // to end.
    if (_viewDiscarded)
    {
        closeDetachedDocument(_document._appDocId);
        ::DocumentData::deallocate(_document._appDocId);
    }

    // Only delete our bridge - Qt's parent-child ownership handles the rest
    // Note: QWebChannel was created with page as parent: new QWebChannel(_webView->page())
    // Qt will automatically delete it when page destructs - manual deletion causes double-free crash with multiple window open
    if (_bridge) {
        delete _bridge;
        _bridge = nullptr;
    }
}

bool WebView::mayDiscardView() const
{
    // The starter screen and the welcome page hold no document of their own. A remote
    // document is driven by the page's collab connection, which a rebuilt page does not
    // take up again. A draft is not saved before the drop, so a rebuilt page loses its edits.
    if (_viewDiscarded || !_bridge || isStarterScreen() || _isWelcome)
        return false;
    if (_document._remoteInfo || isDraft())
        return false;
    if (_document._fileURL.getPath().empty())
        return false;
    // A running presentation ends with the view it was started from.
    if (_webView && _webView->isPresenting())
        return false;
    return true;
}

bool WebView::isReadyToDiscardView() const
{
    // Only a document whose content is already on disk is dropped, so the drop can cost
    // no content at all.
    return !isDocumentModified() && !isSaveInFlight();
}

int WebView::millisecondsUntilViewSettled() const
{
    // A view is kept for a few seconds after it is built, so that switching quickly
    // between more tabs than the limit allows leaves the views it just built alone. The
    // page needs about a second of that to load and rejoin its document.
    constexpr qint64 settleMilliseconds = 5000;
    const qint64 remaining = settleMilliseconds - _viewLiveSince.elapsed();
    if (remaining > 0)
        return static_cast<int>(remaining);

    // The server stops a document that is dropped before it has loaded.
    const auto broker = std::dynamic_pointer_cast<CODocumentBroker>(
        findBrokerByMobileAppDocId(_document._appDocId));
    return broker && broker->hasLoaded() ? 0 : 1000;
}

bool WebView::requestSave(std::function<void(bool)> onComplete)
{
    return _bridge && _bridge->requestSave(std::move(onComplete));
}

void WebView::discardView()
{
    if (_viewDiscarded || !_bridge)
        return;

    LOG_INF("discarding the view of appDocId " << _document._appDocId << ", client fd "
                                               << _document._fakeClientFd);

    endPresentation();
    closeEmbeddedWelcome();

    // Release the connection first, which marks the document as one that is kept loaded
    // with no view of its own.
    _bridge->detachFromView();
    // The bridge belongs to the page and goes with it. The document stays loaded for the
    // next bridge that carries the same appDocId.
    _bridge->keepDocumentLoaded();
    delete _bridge;
    _bridge = nullptr;

    _viewDiscarded = true;
    _webView.reset();
}

void WebView::restoreDiscardedView()
{
    if (!_viewDiscarded)
        return;

    LOG_INF("restoring the view of appDocId " << _document._appDocId);

    createWebEngineView();
    _viewDiscarded = false;

    QWebChannel* channel = new QWebChannel(_webView->page());

    assert(_bridge == nullptr);
    _bridge = new Bridge(channel, this, _document, _webView.get());
    // The page's HULLO takes a fresh socket to the document still loaded under this
    // appDocId, rather than loading the file again.
    _bridge->markDetached();
    channel->registerObject("bridge", _bridge);
    _webView->page()->setWebChannel(channel);

    QUrl url(pageUrl());
    if (_readOnlyNoticeDismissed)
    {
        QUrlQuery query(url);
        query.addQueryItem(QStringLiteral("readonlynoticedismissed"), QStringLiteral("true"));
        url.setQuery(query);
    }
    _webView->load(url);
}

QUrl WebView::pageUrl() const
{
    // A draft stops being one at its Save As, so the flags are not part of _loadedUrl.
    if (!isDraft())
        return QUrl(_loadedUrl);
    return QUrl(_loadedUrl + QStringLiteral("&draft=1")
                + (_draftRecovered ? QStringLiteral("&recovered=1") : QString()));
}

void WebView::onWindowActiveChanged(bool active)
{
    if (active || isStarterScreen() || !_bridge)
        return;

    // Backgrounded: after a debounce, drop this document's own off-screen tiles
    // through its page's blur handler, unless its window is active again by then.
    constexpr int trimDelayMs = 5000;
    QTimer::singleShot(trimDelayMs, _webView.get(), [this]() {
        if (!_bridge || (_mainWindow && _mainWindow->isActiveWindow()))
            return;
        LOG_TRC("trimming off-screen tiles of backgrounded document appDocId="
                << _document._appDocId);
        _bridge->evalJS("if (window.app && window.app.map && window.app.map._docLayer) "
                        "window.app.map._docLayer._onDocumentBlur();");
    });
}

void WebView::setMainWindow(QMainWindow* window)
{
    _mainWindow = window;
    if (_webView)
        _webView->setMainWindow(window);
}

void WebView::requestClose()
{
    if (_onCloseRequest)
    {
        _onCloseRequest();
        return;
    }
    if (_mainWindow)
        _mainWindow->close();
}

void WebView::showEmbeddedWelcome(const QRectF& pageRect, bool inPlace)
{
    if (!_webView || _isWelcome)
        return;

    if (!_embeddedWelcome)
    {
        const std::string welcomePath = getWelcomeSlideshowPath();
        if (!QFileInfo::exists(QString::fromStdString(welcomePath)))
        {
            LOG_WRN("Welcome slideshow not found at: " << welcomePath);
            return;
        }

        _embeddedWelcome = std::make_unique<WebView>(_profile, /*isWelcome*/ true);
        _embeddedWelcome->_isEmbedded = true;
        _embeddedWelcome->webEngineView()->setParent(_webView.get());
        // Escape in the slideshow asks to close it, and the dialog around it closes too. The
        // request comes from inside the slideshow's WebView, so it is deleted a turn later.
        _embeddedWelcome->setOnCloseRequest(
            [this]
            {
                QTimer::singleShot(0, this,
                                   [this]
                                   {
                                       closeEmbeddedWelcome();
                                       evalJS("window.JSDialog?.LatestUpdates?.close();");
                                   });
            });
        // The slideshow reports each time its first slide comes up. The report comes from
        // inside its WebView, so it is handled a turn later.
        _embeddedWelcome->setOnEmbeddedReady(
            [this, view = _embeddedWelcome.get()]
            {
                QTimer::singleShot(0, this,
                                   [this, view]
                                   {
                                       if (_embeddedWelcome.get() == view)
                                           embeddedWelcomeReady(/*held*/ true);
                                   });
            });
        _embeddedWelcome->load(Poco::URI(Poco::Path(welcomePath)));
        LOG_INF("Playing the welcome slideshow inside the view of appDocId "
                << _document._appDocId);
    }

    // A view that is in place keeps its place when it is only asked to load.
    if (inPlace || !_embeddedWelcomeShown)
        _embeddedWelcomeRect = pageRect;
    if (inPlace)
    {
        _embeddedWelcomeShown = true;
        // A view that reports nothing comes into view after a wait.
        if (!_embeddedWelcomeReady)
            QTimer::singleShot(EmbeddedReadyTimeoutMs, this,
                               [this, view = _embeddedWelcome.get()]
                               {
                                   if (_embeddedWelcome.get() == view)
                                       embeddedWelcomeReady(/*held*/ false);
                               });
    }
    placeEmbeddedWelcome();
    // A view that is shown draws its page, also beside the page.
    _embeddedWelcome->webEngineView()->show();
}

void WebView::placeEmbeddedWelcome()
{
    if (!_webView || !_embeddedWelcome)
        return;

    // A widget measures in CSS pixels times the zoom factor of the page. A slideshow with no
    // place on the page, or with nothing drawn yet, stays beside the page at its size.
    const qreal zoom = _webView->zoomFactor();
    const bool inPlace = _embeddedWelcomeShown && _embeddedWelcomeReady;
    QRect rect = QRectF(_embeddedWelcomeRect.x() * zoom, _embeddedWelcomeRect.y() * zoom,
                        _embeddedWelcomeRect.width() * zoom, _embeddedWelcomeRect.height() * zoom)
                     .toRect();
    if (!inPlace)
        rect.moveTo(-rect.width() - 1, 0);
    QWebEngineView* view = _embeddedWelcome->webEngineView();
    // The keyboard reaches the slideshow only while it is in view.
    view->setFocusPolicy(inPlace ? Qt::StrongFocus : Qt::NoFocus);
    view->setGeometry(rect);
    if (inPlace)
        view->raise();
    if (_embeddedWelcomeReady && inPlace != _embeddedWelcomeInPlace)
        pauseEmbeddedWelcome(!inPlace);
    _embeddedWelcomeInPlace = inPlace;
}

void WebView::embeddedWelcomeReady(bool held)
{
    if (_embeddedWelcomeReady)
        return;
    _embeddedWelcomeReady = true;
    if (held)
        pauseEmbeddedWelcome(true);
    placeEmbeddedWelcome();
}

void WebView::pauseEmbeddedWelcome(bool paused)
{
    if (_embeddedWelcome)
        _embeddedWelcome->evalJS(
            std::string("window.app?.map?.slideShowPresenter?.setAutomaticAdvancePaused?.(")
            + (paused ? "true" : "false") + ");");
}

void WebView::embeddedReady()
{
    if (_onEmbeddedReady)
        _onEmbeddedReady();
}

void WebView::hideEmbeddedWelcome()
{
    if (!_embeddedWelcome)
        return;
    _embeddedWelcomeShown = false;
    placeEmbeddedWelcome();
    // The keyboard goes back to the page under the slideshow.
    if (_webView)
        _webView->setFocus();
}

void WebView::closeEmbeddedWelcome()
{
    if (!_embeddedWelcome)
        return;
    _embeddedWelcome.reset();
    _embeddedWelcomeShown = _embeddedWelcomeReady = _embeddedWelcomeInPlace = false;
    if (_webView)
        _webView->setFocus();
}

void WebView::closeCancelled()
{
    if (_onCloseCancelled)
        _onCloseCancelled();
}

void WebView::discardDraft()
{
    if (_draftPath.isEmpty())
        return;
    // Closing the last session saves a modified document; unmodified, the save is skipped.
    if (_document._fakeClientFd != -1)
    {
        const std::string unmodified =
            "uno .uno:Modified {\"Modified\":{\"type\":\"boolean\",\"value\":\"false\"}}";
        fakeSocketWriteQueue(_document._fakeClientFd, unmodified.data(), unmodified.size());
    }
    drafts::discard(_draftPath.toStdString());
    _draftPath.clear();
}

void WebView::updateTitle(const QString& docTitle)
{
    _docTitle = docTitle;
    const QString windowTitle = composedWindowTitle();
    if (_onTitleChange)
        _onTitleChange(windowTitle);
    else if (_mainWindow)
        _mainWindow->setWindowTitle(windowTitle);
}

void WebView::onDocumentUnmodified()
{
    if (_onUnmodified)
        _onUnmodified();
}

void WebView::onDocumentModifiedStatusChanged(bool modified)
{
    if (_onModifiedStatusChange)
        _onModifiedStatusChange(modified);
}

void WebView::updateThumbnail(const std::string& dataUrl)
{
    constexpr std::string_view prefix = "data:image/png;base64,";
    if (!dataUrl.starts_with(prefix))
        return;

    QImage image;
    const QByteArray base64 = QByteArray::fromStdString(dataUrl.substr(prefix.size()));
    if (!image.loadFromData(QByteArray::fromBase64(base64), "PNG"))
        return;

    const bool isFirstThumbnail = _thumbnail.isNull();
    _thumbnail = std::move(image);
    if (_onThumbnailChange)
        _onThumbnailChange(isFirstThumbnail);
}

QString WebView::documentTitle() const
{
    const qsizetype dot = _docTitle.lastIndexOf(QLatin1Char('.'));
    return isDraft() && dot > 0 ? _docTitle.left(dot) : _docTitle;
}

QString WebView::documentPath() const
{
    if (isStarterScreen() || _isWelcome || _document._remoteInfo || isDraft()
        || _document._fileURL.getScheme() != "file")
        return QString();
    return QString::fromStdString(Poco::Path(_document._fileURL.getPath()).toString());
}

QString WebView::composedWindowTitle() const
{
    if (_docTitle.isEmpty())
        return QStringLiteral(APP_NAME);
    const QString docPart =
        isDraft() ? QObject::tr("%1 (Draft)").arg(documentTitle()) : _docTitle;
    return docPart + QStringLiteral(" - ") + QStringLiteral(APP_NAME);
}

std::optional<bool> portalPrefersDark()
{
    static const std::optional<bool> cached = []() -> std::optional<bool> {
        QDBusMessage message = QDBusMessage::createMethodCall(
            "org.freedesktop.portal.Desktop",
            "/org/freedesktop/portal/desktop",
            "org.freedesktop.portal.Settings",
            "Read"
        );
        message << "org.freedesktop.appearance" << "color-scheme";

        QDBusReply<QVariant> reply = QDBusConnection::sessionBus().call(message);
        if (!reply.isValid()) return std::nullopt;

        QVariant v = reply.value();
        if (v.userType() == qMetaTypeId<QDBusVariant>())
            v = qvariant_cast<QDBusVariant>(v).variant();

        bool ok = false;
        const uint code = v.toUInt(&ok);
        if (!ok || code == 0) return std::nullopt;     // 0 = no preference
        if (code == 1) return true;                    // 1 = prefer dark
        if (code == 2) return false;                   // 2 = prefer light
        return std::nullopt;
    }();
    return cached;
}

QString WebView::docTypeFromExtension(const QString& filePath)
{
    const QString ext = QFileInfo(filePath).suffix().toLower();
    return QString::fromStdString(FileExtensions::docTypeFromSuffix(ext.toStdString()));
}

void WebView::load(const Poco::URI& fileURL, bool isStarterMode, bool asDraft,
                   bool recoveredDraft)
{
    if (isStarterMode)
    {
        // Starter screen mode: no COOLWSD connection needed
        _document = {
            ._fileURL = {},
            ._fakeClientFd = -1,
            ._appDocId = 0,
            ._remoteInfo = {},
        };
        _docType = QStringLiteral("starter");
    }
    else
    {
        // Normal document mode
        _document = {
            ._fileURL = fileURL,
            ._fakeClientFd = fakeSocketSocket(),
            ._appDocId = coda::generateNewAppDocId(),
            ._remoteInfo = {},
        };
        _docType = _isWelcome ? QStringLiteral("welcome")
                              : docTypeFromExtension(QString::fromStdString(fileURL.getPath()));
        LOG_INF("load into webview with appDocId " << _document._appDocId << ", client fd "
                                                   << _document._fakeClientFd << ", file "
                                                   << _document._fileURL.toString());
    }

    if (asDraft)
    {
        _draftPath = QString::fromStdString(fileURL.getPath());
        _draftRecovered = recoveredDraft;
        // The name may have belonged to a draft discarded earlier in this
        // run; unmark it so the next startup cannot delete the live draft.
        drafts::unmarkForDeletion(fileURL.getPath());
    }

    // setup js c++ communication
    QWebChannel* channel = new QWebChannel(_webView->page());

    assert(_bridge == nullptr);
    _bridge = new Bridge(channel, this, _document, _webView.get());
    channel->registerObject("bridge", _bridge);
    _webView->page()->setWebChannel(channel);

    Poco::Path coolHtmlPath(getBrowserDistDir());
    coolHtmlPath.append("cool-qt.html");
    Poco::URI urlAndQuery(coolHtmlPath);
    urlAndQuery.setScheme("file");
    for (const auto& [name, value] : coda::pageSettings(!isStarterMode))
        urlAndQuery.addQueryParameter(name, value);

    if (isStarterMode)
    {
        urlAndQuery.addQueryParameter("starterMode", "true");
    }
    else
    {
        urlAndQuery.addQueryParameter("file_path", _document._fileURL.toString());
        urlAndQuery.addQueryParameter(
            "permission", CODAConfig::instance().isForcedReadOnly() ? "readonly" : "edit");
        urlAndQuery.addQueryParameter("appdocid", std::to_string(_document._appDocId));
        urlAndQuery.addQueryParameter("userinterfacemode", "notebookbar");
        // Enables the "See revision history" menu and backstage entries.
        urlAndQuery.addQueryParameter("revisionhistory", "1");
    }

    if (!isStarterMode)
    {
        // A draft opens ready to edit. An existing file opens read-only until the user
        // chooses to edit it, unless it was asked to open ready to edit.
        if (!asDraft && !CODAConfig::instance().startsInEditMode())
            urlAndQuery.addQueryParameter("startreadonly", "true");
        if (_isWelcome)
        {
            urlAndQuery.addQueryParameter("welcome", "true");
            urlAndQuery.addQueryParameter("vector", "true");
        }
        if (_isEmbedded)
            urlAndQuery.addQueryParameter("embedded", "true");
    }

    const std::string urlAndQueryStr = urlAndQuery.toString();
    LOG_TRC("Open URL: " << urlAndQueryStr);
    _loadedUrl = QString::fromStdString(urlAndQueryStr);

    if (isStarterMode)
    {
        updateTitle(QApplication::translate("WebView", "Start"));
    }
    else
    {
        const std::optional<RecoveredDocuments::Document> recovered =
            RecoveredDocuments::Registry::instance().find(_document._fileURL.getPath());
        Poco::Path uriPath(_document._fileURL.getPath());
        updateTitle(QString::fromStdString(recovered && recovered->originalUri.empty()
                                               ? RecoveredDocuments::nameWithoutOriginal(*recovered)
                                               : uriPath.getFileName()));
    }

    _webView->load(pageUrl());
}

void WebView::openSecondaryView()
{
    // A remote document is driven by the page's own collab connection, which another page
    // would not share.
    if (_isSecondaryView || _viewDiscarded || !showsLocalDocument())
    {
        LOG_WRN("No secondary view for appDocId " << _document._appDocId);
        return;
    }

    auto* view = new WebView(_profile);
    view->_isSecondaryView = true;
    StandaloneWindow* window = StandaloneWindow::wrap(view);
    _secondaryViewWindows.removeAll(nullptr);
    _secondaryViewWindows.append(window);

    // The window title tells the views apart.
    const QString suffix = QStringLiteral(" (view %1)").arg(_nextViewNumber++);
    view->setOnTitleChange([window, suffix](const QString& title)
                           { window->setWindowTitle(title + suffix); });

    view->loadAsSecondaryView(*this);
}

void WebView::loadAsSecondaryView(const WebView& first)
{
    // The same file and appDocId reach the document broker that is already open. It adds a
    // session for this view, as for one more user.
    _document = {
        ._fileURL = first._document._fileURL,
        ._fakeClientFd = fakeSocketSocket(),
        ._appDocId = first._document._appDocId,
        ._remoteInfo = {},
    };
    _docType = first._docType;
    LOG_INF("load a secondary view of appDocId " << _document._appDocId << " with client fd "
                                              << _document._fakeClientFd);

    QWebChannel* channel = new QWebChannel(_webView->page());
    assert(_bridge == nullptr);
    _bridge = new Bridge(channel, this, _document, _webView.get(), /*secondaryView*/ true);
    channel->registerObject("bridge", _bridge);
    _webView->page()->setWebChannel(channel);

    QUrl url(first._loadedUrl);
    QUrlQuery query(url);
    query.addQueryItem(QStringLiteral("secondaryview"), QStringLiteral("true"));
    url.setQuery(query);
    _loadedUrl = url.toString();

    updateTitle(first._docTitle);
    _webView->load(url);
}

Poco::URI::QueryParameters coda::pageSettings(bool forDocument)
{
    const std::string uiLanguage = getUILanguage();
    Poco::URI::QueryParameters settings = {
        { "lang", uiLanguage },
        { "dir", LangUtil::isRtlLanguage(uiLanguage) ? "rtl" : "" },
    };

    if (forDocument && CODAConfig::instance().wantsVector())
        settings.emplace_back("vector", "true");

    const std::optional<bool> webGL = CODAConfig::instance().webGL();
    if (forDocument && webGL)
        settings.emplace_back("webgl", *webGL ? "true" : "false");

    const int messageDelay = CODAConfig::instance().messageDelay();
    if (forDocument && messageDelay > 0)
        settings.emplace_back("messagedelay", std::to_string(messageDelay));

    settings.emplace_back("darkTheme", coda::prefersDarkMode() ? "true" : "false");

    return settings;
}

bool coda::prefersDarkMode()
{
    // The user's saved choice wins, otherwise follow the system theme.
    return Desktop::getDarkMode().value_or(portalPrefersDark().value_or(false));
}

QColor coda::themeBackgroundColor(bool dark)
{
    return dark ? QColor(0x12, 0x12, 0x12) : QColor(0xf8, 0xf9, 0xfa);
}

QString WebView::createNewDocumentFile(const std::string& templateType, const std::string& templatePath, const std::string& basename)
{
    // Get template file path
    bool bUsedRequestedTemplate = false;
    Poco::Path templatePathObj =
        getTemplatePath(templateType, templatePath, &bUsedRequestedTemplate);

    // Get document name prefix and extension based on template type
    auto [docNamePrefix, extension] = getDocumentNameInfo(templateType, basename);

    // The copy is named as the document that the template creates, for example .docx for a .dotx
    // template. The engine converts a template that it loads under such a name to that document.
    if (bUsedRequestedTemplate)
    {
        const std::string documentExtension =
            UserTemplates::documentExtensionOfFile(templatePathObj.getFileName());
        if (!documentExtension.empty())
            extension = QString::fromStdString(documentExtension);
    }

    // A template carrying an l10n stream is translated in place by the kit when the copy is
    // loaded.
    return QString::fromStdString(drafts::createFromTemplate(
        templatePathObj.toString(), docNamePrefix.toStdString(), extension.toStdString()));
}

bool WebView::isTemplate(const std::string& fileName)
{
    // Opening a template creates a new document based on it rather than editing the template
    // itself.
    return !UserTemplates::documentTypeOfTemplate(fileName).empty();
}

WebView* WebView::openTemplateAsNewDocument(QWebEngineProfile* profile,
                                            const Poco::URI& templateURL)
{
    const std::string templatePath = templateURL.getPath();
    const QFileInfo templateInfo(QString::fromStdString(templatePath));

    // The copy keeps the template's file name so the Save As dialog
    // suggests it.
    const std::string workingCopyPath =
        drafts::createFromTemplate(templatePath, templateInfo.completeBaseName().toStdString(),
                                   templateInfo.suffix().toStdString());
    if (workingCopyPath.empty())
        return nullptr;

    const Poco::URI workingCopyURI{ Poco::Path(workingCopyPath) };
    TabbedWindow* window = TabbedWindow::getOrCreate(profile);
    const int tabId = window->manager()->addDocumentTab(workingCopyURI, /*asDraft*/ true);
    return window->manager()->webViewForTab(tabId);
}

void WebView::recoveredDocumentClosed()
{
    RecoveredDocuments::endReopeningIfDecided();
}

WebView* WebView::findOpenDocument(const Poco::URI& documentURI)
{
    if (documentURI.empty())
        return nullptr;

    for (WebView* instance : s_instances)
    {
        if (!instance->_isSecondaryView
            && instance->_document._fileURL.getPath() == documentURI.getPath())
        {
            return instance;
        }
    }
    return nullptr;
}

std::set<std::string> WebView::openDocumentURIs()
{
    std::set<std::string> result;
    for (const WebView* instance : s_instances)
    {
        if (!instance->_document._fileURL.empty())
            result.insert(instance->_document._fileURL.toString());
    }
    return result;
}

void WebView::activateWindow()
{
    if (auto* tw = qobject_cast<TabbedWindow*>(_mainWindow))
        tw->activateTabFor(this); // raises and activates the window itself
    else if (_mainWindow)
        surfaceWindow(_mainWindow);
}

void WebView::closeWaitsForSave(std::function<void(bool)> then)
{
    if (_bridge)
        _bridge->closeWaitsForSave(std::move(then));
}

bool WebView::isSaveInFlight() const
{
    return _bridge && _bridge->isSaveInFlight();
}

void WebView::onSaveComplete(std::function<void(bool)> callback)
{
    if (_bridge)
        _bridge->onSaveComplete(std::move(callback));
    else if (callback)
        callback(true);
}

bool WebView::isReadyToClose() const
{
    return !_bridge || _bridge->isReadyToClose();
}

void WebView::markReadyToClose()
{
    if (_bridge)
        _bridge->markReadyToClose();
}

void WebView::saveAndClose()
{
    if (_bridge)
        _bridge->saveAndClose();
}

void WebView::evalJS(const std::string& script)
{
    if (_bridge)
        _bridge->evalJS(script);
}

void WebView::sendCollabBye()
{
    if (_bridge)
        _bridge->sendCollabBye();
}

bool WebView::isDocumentModified() const
{
    return _bridge && _bridge->isModified();
}

void WebView::endPresentation()
{
    if (_webView)
        _webView->endPresentation();
}

void WebView::applyUIZoom(QWebEngineView* view)
{
    const int percent = Desktop::getUIZoomPercent();
    if (percent > 0)
    {
        // QtWebEngine accepts zoom factors from 0.25 to 5.0.
        view->setZoomFactor(std::clamp(percent / 100.0, 0.25, 5.0));
    }
    else
    {
        // No explicit zoom: reset to 1.0 and follow the system text scaling,
        // which arrives asynchronously from the desktop portal.
        view->setZoomFactor(1.0);
        queryGnomeFontScalingUpdateZoom(view);
    }
}

void WebView::followUIZoom(QWebEngineView* view)
{
    std::erase(s_zoomFollowers, nullptr);
    s_zoomFollowers.emplace_back(view);
    applyUIZoom(view);
}

void WebView::applyUIZoomToAll()
{
    for (const QPointer<QWebEngineView>& follower : s_zoomFollowers)
        if (follower)
            applyUIZoom(follower);
}

void WebView::tellPagesProviderFilesChanged()
{
    // A discarded tab has no view, and reads the files when it loads again.
    for (WebView* instance : s_instances)
        if (instance->_webView)
            instance->_webView->page()->runJavaScript(
                QStringLiteral("window.app?.map?.backstageView?.onProviderFilesChanged();"));
}

void WebView::queryGnomeFontScalingUpdateZoom(QWebEngineView* view)
{
    QDBusInterface portalInterface("org.freedesktop.portal.Desktop",
                                   "/org/freedesktop/portal/desktop",
                                   "org.freedesktop.portal.Settings",
                                   QDBusConnection::sessionBus());

    if (!portalInterface.isValid())
        return;

    QDBusPendingCall pendingCall = portalInterface.asyncCall("Read",
                                                              "org.gnome.desktop.interface",
                                                              "text-scaling-factor");

    // The watcher is a child of view, so no reply arrives after view is deleted.
    QDBusPendingCallWatcher* watcher = new QDBusPendingCallWatcher(pendingCall, view);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished,
                     [view](QDBusPendingCallWatcher* finishedCall)
                     {
                         QDBusPendingReply<QVariant> reply = *finishedCall;
                         finishedCall->deleteLater();

                         if (reply.isError())
                             return;

                         QVariant result = reply.value();
                         // reply seems to be a (<<scalingFactor>>,)
                         // i.e. a tuple where there's a double nested variant as the first element.
                         if (!result.canConvert<QDBusVariant>())
                             return;

                         QDBusVariant dbusVariant = result.value<QDBusVariant>();
                         QVariant innerVariant = dbusVariant.variant();

                         // unwrap nested QDBusVariant if present
                         if (innerVariant.canConvert<QDBusVariant>())
                         {
                             QDBusVariant innerDbusVariant = innerVariant.value<QDBusVariant>();
                             innerVariant = innerDbusVariant.variant();
                         }

                         // The user may have picked an explicit zoom while
                         // this query was in flight; that choice wins.
                         if (Desktop::getUIZoomPercent() > 0)
                             return;

                         bool ok;
                         double factor = innerVariant.toDouble(&ok);
                         if (ok)
                             view->setZoomFactor(factor);
                     });
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
