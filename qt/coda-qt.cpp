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

#include <wsd/Extensions.hpp>
#include <wsd/COOLWSD.hpp>
#include <common/CODAConfig.hpp>
#include <qt/CODocumentBroker.hpp>
#include <qt/CursorFix.hpp>
#include <qt/DBusService.hpp>
#include <net/FakeSocket.hpp>
#include <common/DraftStore.hpp>
#include <common/FileUtil.hpp>
#include <common/Log.hpp>
#include <common/RecoveredDocuments.hpp>
#include <common/SettingsStorage.hpp>
#include <common/Util.hpp>
#include <qt/TabManager.hpp>
#include <qt/TabbedWindow.hpp>
#include <qt/WebView.hpp>
#include <qt/bridge.hpp>
#include <qt/qt.hpp>

#include <Poco/File.h>
#include <Poco/Path.h>
#include <Poco/URI.h>

#include <QApplication>
#include <QByteArray>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusReply>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QString>
#include <QTranslator>
#include <QVBoxLayout>
#include <QWebEngineProfile>
#include <QWebEngineUrlScheme>

#include <pwd.h>

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <langinfo.h>
#include <optional>

const char* user_name = nullptr;

int coolwsd_server_socket_fd = -1;
static COOLWSD* coolwsd = nullptr;
static std::thread coolwsdThread;
static std::atomic<bool> coolwsdThreadEnded = false;

// Disable accessibility
void disableA11y() { qputenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON", "0"); }

namespace
{
    const char* getUserName()
    {
        static QByteArray storage;
        storage.clear();

        QDBusMessage message = QDBusMessage::createMethodCall(
            "org.freedesktop.portal.Desktop",
            "/org/freedesktop/portal/desktop",
            "org.freedesktop.portal.Accounts",
            "GetUserInformation"
        );

        QDBusReply<QVariantMap> reply = QDBusConnection::sessionBus().call(message);

        if (reply.isValid()) {
            QVariantMap map = reply.value();

            QString realName = map.value("realName").toString();
            QString userName = map.value("userName").toString();

            QString chosen;
            if (!realName.isEmpty())
                chosen = realName;
            else if (!userName.isEmpty())
                chosen = userName;

            if (!chosen.isEmpty()) {
                storage = chosen.toUtf8();
                return storage.constData();
            }
        }

        // fallback to /etc/passwd

        struct passwd *pw = getpwuid(getuid());
        if (pw) {
            if (pw->pw_gecos && pw->pw_gecos[0] != '\0') {
                QString gecos = QString::fromLocal8Bit(pw->pw_gecos);
                QString full = gecos.section(',', 0, 0);

                if (!full.isEmpty()) {
                    storage = full.toUtf8();
                    return storage.constData();
                }
            }

            // fallback to Linux username
            storage = QByteArray(pw->pw_name);
            return storage.constData();
        }

        return nullptr;
    }

    void stopServer()
    {
        LOG_TRC("Requesting shutdown");
        SigUtil::requestShutdown();

        // The kit can still wait for the GUI thread (a clipboard read) while it closes the last
        // document, so keep Qt events running until the server ends.
        while (!coolwsdThreadEnded)
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);

        // wait until coolwsdThread is torn down, so that we don't start cleaning up too early
        coolwsdThread.join();

        QWebEngineProfile* profile = Application::getProfile();
        if (profile) {
            profile->deleteLater();
        }
    }

    void updateBrowserEnvironment(void)
    {
        const char *varName = "QTWEBENGINE_CHROMIUM_FLAGS";
        std::string val = (getenv(varName) ? getenv(varName) : "");
        // cool#14039: renderer accessibility triggers a check-box state crash, so
        // it is disabled unless QT_ACCESSIBILITY=1 (e.g. for screen-reader / Orca
        // testing).
        const char *a11y = getenv("QT_ACCESSIBILITY");
        if (!a11y || std::strcmp(a11y, "1") != 0)
            val = "--disable-renderer-accessibility --force-renderer-accessibility=false " + val;
        setenv(varName, val.c_str(), 1);
    }

    // The last run left recovered documents that the user has not decided on, or ended without
    // a normal exit while they were open. The user picks the documents that open now, and
    // the others are discarded. Nothing is returned when the user closes the dialog.
    std::optional<std::vector<RecoveredDocuments::Document>>
    pickRecoveredFilesToReopen(const std::vector<RecoveredDocuments::Document>& documents)
    {
        QDialog dialog;
        dialog.setWindowTitle(
            QObject::tr("%1 Document Recovery").arg(QApplication::applicationName()));
        dialog.setMinimumWidth(680);
        QVBoxLayout* layout = new QVBoxLayout(&dialog);

        QLabel* label = new QLabel(QObject::tr("%1 could not finish recovering the documents "
                                               "you were working on. Click 'Recover Selected' to "
                                               "recover the selected documents and discard the "
                                               "others, or click 'Discard All' to discard all of "
                                               "them.")
                                       .arg(QApplication::applicationName()),
                                   &dialog);
        label->setWordWrap(true);
        layout->addWidget(label);

        QListWidget* list = new QListWidget(&dialog);
        for (const RecoveredDocuments::Document& document : documents)
        {
            const std::string originalPath = document.originalUri.empty()
                                                 ? std::string()
                                                 : Poco::URI(document.originalUri).getPath();
            QListWidgetItem* item = new QListWidgetItem(
                QString::fromStdString(RecoveredDocuments::shownName(document)), list);
            item->setToolTip(QString::fromStdString(originalPath));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Checked);
        }
        layout->addWidget(list);

        QDialogButtonBox* buttons = new QDialogButtonBox(&dialog);
        buttons->addButton(QObject::tr("Recover Selected"), QDialogButtonBox::AcceptRole)
            ->setDefault(true);
        QPushButton* discardAllButton =
            buttons->addButton(QObject::tr("Discard All"), QDialogButtonBox::DestructiveRole);
        bool discardAll = false;
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(discardAllButton, &QPushButton::clicked, &dialog,
                         [&dialog, &discardAll]
                         {
                             discardAll = true;
                             dialog.accept();
                         });
        layout->addWidget(buttons);

        while (dialog.exec() == QDialog::Accepted)
        {
            std::vector<RecoveredDocuments::Document> picked;
            for (int row = 0; row < list->count(); ++row)
            {
                if (!discardAll && list->item(row)->checkState() == Qt::Checked)
                    picked.push_back(documents[row]);
            }
            const QString question =
                discardAll ? QObject::tr("Are you sure you want to discard all the documents?")
                           : QObject::tr("Are you sure you want to discard the documents that "
                                         "are not selected?");
            discardAll = false;
            if (picked.size() == documents.size() ||
                QMessageBox::warning(&dialog, QObject::tr("Document Recovery"), question,
                                     QMessageBox::Discard | QMessageBox::Cancel,
                                     QMessageBox::Cancel) == QMessageBox::Discard)
                return picked;
        }
        return std::nullopt;
    }
} // namespace

int main(int argc, char** argv)
{
    // The embedded engine needs a UTF-8 locale to open documents whose file
    // names contain non-ASCII characters (e.g. "Névtelen.odt"). The server
    // (COOLWSD::innerMain) forces this for itself, but deliberately exempts
    // QTAPP so we don't clobber the user's LC_ALL. An invalid or non-UTF-8
    // LANG (such as "hu" rather than "hu_HU.UTF-8") otherwise leaves LC_CTYPE
    // at ASCII, and the engine's osl text encoding falls back to ASCII_US and
    // fails to open the file. Force only LC_CTYPE, and only when the codeset
    // isn't already UTF-8, so the user's language and number/date formatting
    // are preserved. Setting it before QApplication (which runs
    // setlocale(LC_ALL, "")) makes the LC_CTYPE environment variable win for
    // that category process-wide.
    std::setlocale(LC_ALL, "");
    if (std::strcmp(nl_langinfo(CODESET), "UTF-8") != 0)
    {
        const char* loc = std::setlocale(LC_CTYPE, "C.UTF-8");
        if (!loc)
            loc = std::setlocale(LC_CTYPE, "en_US.UTF-8");
        if (loc)
            ::setenv("LC_CTYPE", loc, 1);
    }

    // Must run before QApplication.
    // LocalScheme + LocalAccessAllowed lets the file:// page reach cool:.
    // FetchApiAllowed lets the page download from cool: with fetch().
    {
        QWebEngineUrlScheme scheme("cool");
        scheme.setSyntax(QWebEngineUrlScheme::Syntax::Path);
        scheme.setFlags(QWebEngineUrlScheme::SecureScheme
                      | QWebEngineUrlScheme::LocalScheme
                      | QWebEngineUrlScheme::LocalAccessAllowed
                      | QWebEngineUrlScheme::CorsEnabled
                      | QWebEngineUrlScheme::FetchApiAllowed);
        QWebEngineUrlScheme::registerScheme(scheme);
    }

    // ContentSecurityPolicyIgnored lets a page from a COOL server load scripts from coollocal:.
    {
        QWebEngineUrlScheme scheme("coollocal");
        scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
        scheme.setFlags(QWebEngineUrlScheme::SecureScheme
                      | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
                      | QWebEngineUrlScheme::CorsEnabled
                      | QWebEngineUrlScheme::FetchApiAllowed);
        QWebEngineUrlScheme::registerScheme(scheme);
    }

    QApplication app(argc, argv);

    installBitmapCursorFix();

    user_name = getUserName();

    updateBrowserEnvironment();

    // The catalog name follows the UI language, so ca-valencia (from a locale with the valencia
    // modifier) looks for coda_ca_valencia. The catalog of the language alone, coda_ca, is
    // installed first, and Qt searches the last installed catalog first, so a string that
    // coda_ca_valencia lacks shows in Catalan. QTranslator::load falls back to coda_ca itself when
    // there is no coda_ca_valencia.
    QString locale = QString::fromStdString(getUILanguage()).replace('-', '_');
    QString language = locale.section('_', 0, 0);
    QString appDir = QCoreApplication::applicationDirPath();
    QString dataDir = QDir(appDir + "/../share/coda-qt").absolutePath();

    QTranslator languageTranslator;
    QTranslator translator;
    for (const QString& dir : { appDir + "/translations", dataDir + "/translations" })
    {
        if (!translator.load("coda_" + locale, dir))
            continue;
        if (languageTranslator.load("coda_" + language, dir)
            && languageTranslator.filePath() != translator.filePath())
            app.installTranslator(&languageTranslator);
        app.installTranslator(&translator);
        break;
    }

    // default application name and version, the latter is what --version prints
    QApplication::setApplicationName(APP_NAME);
    QApplication::setApplicationVersion(
        QString::fromStdString(Util::getCoolVersion() + " (git hash: " + Util::getCoolVersionHash() + ")"));
    // Lets window managers associate our windows with the installed desktop file.
    QGuiApplication::setDesktopFileName("com.collaboraoffice.Office");
    QApplication::setWindowIcon(QIcon::fromTheme("com.collaboraoffice.Office.startcenter"));

    QCommandLineParser argParser;
    argParser.setApplicationDescription("Collabora Office - Desktop Office Suite");
    argParser.addHelpOption();
    argParser.addVersionOption();

    QCommandLineOption debugOption(
        QStringList() << "d" << "debug",
        "Enable debug output (shortcut for --log-level=trace)."
    );
    QCommandLineOption forcedReadOnlyOption(
        QStringList() << "readonly",
        "Open Collabora Office in read-only mode, only for document viewing."
    );
    QCommandLineOption editOption(
        QStringList() << "edit",
        "Open a document ready to edit, rather than read-only with an Edit button."
    );
    QCommandLineOption webGLOption(
        QStringList() << "webgl",
        "Draw 3D scenes with WebGL in the page (on), or as pictures from the engine (off).",
        "on|off"
    );
    QCommandLineOption logLevelOption(
        QStringList() << "log-level",
        "Set log level (none, fatal, critical, error, warning, notice, information, debug, trace).",
        "level",
        "warning"
    );
    QCommandLineOption logDisabledAreasOption(
        QStringList() << "log-disabled-areas",
        "Comma-separated list of log areas to disable (Generic, Pixel, Socket, WebSocket, Http, WebServer, Storage, WOPI, Admin, Javascript).",
        "areas",
        "Socket,WebSocket,Admin,Pixel"
    );
    QCommandLineOption textDocumentOption(
        QStringList() << "textdocument" << "writer",
        "Create a new text document."
    );
    QCommandLineOption spreadsheetOption(
        QStringList() << "spreadsheet" << "calc",
        "Create a new spreadsheet."
    );
    QCommandLineOption presentationOption(
        QStringList() << "presentation" << "impress",
        "Create a new presentation."
    );
    QCommandLineOption drawingOption(
        QStringList() << "drawing" << "draw",
        "Create a new vector drawing."
    );
    argParser.addOption(debugOption);
    argParser.addOption(forcedReadOnlyOption);
    argParser.addOption(editOption);
    argParser.addOption(webGLOption);
    argParser.addOption(logLevelOption);
    argParser.addOption(logDisabledAreasOption);
    argParser.addOption(textDocumentOption);
    argParser.addOption(spreadsheetOption);
    argParser.addOption(presentationOption);
    argParser.addOption(drawingOption);
    argParser.addPositionalArgument("DOCUMENT", "Document file(s) to open", "[DOCUMENT...]");
    argParser.process(app);
    QStringList files = argParser.positionalArguments();

    std::string logLevel = argParser.value(logLevelOption).toStdString();
    bool debugMode = argParser.isSet(debugOption);
    if (debugMode)
        logLevel = "trace";

    // Disable QtWebEngine's JavaScript console logging (js: ... messages) unless
    // in debug mode or user has set QT_LOGGING_RULES environment variable
    if (!debugMode && !qEnvironmentVariableIsSet("QT_LOGGING_RULES"))
        QLoggingCategory::setFilterRules(QStringLiteral("js=false"));

    bool forcedReadOnly = argParser.isSet(forcedReadOnlyOption);
    CODAConfig::instance().setForcedReadOnly(forcedReadOnly);
    CODAConfig::instance().setStartInEditMode(argParser.isSet(editOption));
    if (argParser.isSet(webGLOption))
    {
        const QString webGL = argParser.value(webGLOption).toLower();
        if (webGL == "on")
            CODAConfig::instance().setWebGL(true);
        else if (webGL == "off")
            CODAConfig::instance().setWebGL(false);
        else
        {
            std::fprintf(stderr, "--webgl takes on or off, not %s\n", webGL.toUtf8().constData());
            return 1;
        }
    }

    Log::initialize(QApplication::applicationName().toStdString(), logLevel);
    Log::setDisabledAreas(argParser.value(logDisabledAreasOption).toStdString());

    ProcUtil::setThreadName("main");

    fakeSocketSetLoggingCallback([](const std::string& line) { LOG_TRC_NOFILE(line); });

    QStringList absoluteFiles;
    QString templateType;

    if (files.size() > 0)
    {
        // Convert relative paths to absolute paths
        for (const QString& file : files)
        {
            QFileInfo fileInfo(file);
            absoluteFiles << fileInfo.absoluteFilePath();
        }
    }
    else
    {
        if (argParser.isSet(presentationOption))
            templateType = "impress";
        else if (argParser.isSet(spreadsheetOption))
            templateType = "calc";
        else if (argParser.isSet(textDocumentOption))
            templateType = "writer";
        else if (argParser.isSet(drawingOption))
            templateType = "draw";
    }

    // single-instance using DBus: try to forward to existing instance
    if (DBusService::tryForwardToExistingInstance(absoluteFiles, templateType))
    {
        // Successfully forwarded to existing instance, exit
        return 0;
    }

    // The engine's xmlsecurity initializes NSS at startup and fails ("Error
    // initializing security context") when no Mozilla profile is available. We
    // don't have one on the desktop, so point NSS at a dedicated directory
    // under the app's config and let it create an empty database there. The
    // 'sql:' prefix forces the modern SQLite-based store (the legacy DBM format
    // NSS would otherwise default to is read-only/deprecated on most distros).
    {
        Poco::Path nssdb = Desktop::getConfigPath();
        nssdb.append("nssdb");
        Poco::File(nssdb).createDirectories();
        const std::string nssEnv = "sql:" + nssdb.toString();
        setenv("MOZILLA_CERTIFICATE_FOLDER", nssEnv.c_str(), 1);
    }

    // Every document gets the Qt app's broker subclass, which
    // routes print and export-as through the document's own poll thread.
    DocumentBroker::setBrokerFactory(
        [](DocumentBroker::ChildType type, const std::string& uri, const Poco::URI& uriPublic,
           const std::string& docKey, const std::string& configId,
           unsigned mobileAppDocId) -> std::shared_ptr<DocumentBroker>
        {
            return std::make_shared<CODocumentBroker>(type, uri, uriPublic, docKey, configId,
                                                      mobileAppDocId);
        });

#if ENABLE_DEBUG
    Extensions::synthesizeBuiltinExtensionsIndex(getBrowserDistDir() + "/extensions");
#endif

    // COOLWSD in a background thread
    coolwsdThread = std::thread(
        []
        {
            ProcUtil::setThreadName("app");
            char* argv_local[2] = { strdup("coda"), nullptr };
            coolwsd = new COOLWSD();
            coolwsd->run(1, argv_local);
            delete coolwsd;
            LOG_TRC("One run of COOLWSD completed");
            coolwsdThreadEnded = true;
            QMetaObject::invokeMethod(qApp, [] {}, Qt::QueuedConnection);
        });

    Application::initialize();

    // register DBus service and object
    DBusService* dbusService = new DBusService(&app);
    DBusService::registerService(dbusService);

    drafts::initialize(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString());
    drafts::deleteMarked();

    coda::initializeVersionStore();

    // The engine starts with the first document, so the documents of the emergency save are read
    // from its profile before any document opens. Forced read-only mode could not save them, and
    // an instance that does not own the drafts shares the profile with the one that does, so
    // in both cases they stay for the next normal run.
    std::vector<RecoveredDocuments::Document> recovered;
    if (!CODAConfig::instance().isForcedReadOnly() && drafts::isOwner())
    {
        const std::string configPath = Desktop::getConfigPath().toString();
        recovered = RecoveredDocuments::takeOver(configPath + "/user",
                                                 QDir::tempPath().toStdString(),
                                                 Bridge::remoteCopyPathPrefix().toStdString(),
                                                 configPath);
    }

    // A document that the user does not pick is discarded, and so is its draft. When the user
    // closes the dialog, the app does not start, and the next start asks again.
    const std::optional<std::vector<RecoveredDocuments::Document>> reopened =
        RecoveredDocuments::documentsToReopen(
            std::move(recovered), pickRecoveredFilesToReopen,
            [](const RecoveredDocuments::Document& document)
            {
                const std::string path = RecoveredDocuments::loadPath(document);
                if (drafts::contains(path))
                    drafts::discard(path);
            });
    if (!reopened)
    {
        stopServer();
        return 0;
    }
    const bool openedRecovered = !reopened->empty() && coda::openRecoveredFiles(*reopened);

    // Forced read-only mode could not save the drafts; the files stay for
    // the next normal run.
    bool recoveredDrafts = false;
    if (!CODAConfig::instance().isForcedReadOnly())
        recoveredDrafts = coda::recoverDrafts();

    // When none of the files named exists, the app starts as it does without them.
    const bool openedFiles = !absoluteFiles.isEmpty() && coda::openFiles(absoluteFiles);
    if (!openedFiles && !templateType.isEmpty())
    {
        coda::openNewDocument(templateType.toStdString(), {}, {});
    }
    else if (!openedFiles && !recoveredDrafts && !openedRecovered)
    {
        // The start page is the first tab of a window, and a document opened from it takes its
        // place in that window.
        TabbedWindow::getOrCreate(Application::getProfile())->manager()->addStarterTab();
    }

    auto const ret = app.exec();
    stopServer();
    // A recovered document that the user has not decided on makes the next start ask.
    RecoveredDocuments::endReopeningIfDecided();
    return ret;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
