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

#include "DBusService.hpp"
#include <qt/TabbedWindow.hpp>
#include <qt/TabManager.hpp>
#include <qt/WebView.hpp>
#include <qt/WindowUtils.hpp>
#include <qt/bridge.hpp>
#include <common/CODAConfig.hpp>
#include <common/DraftStore.hpp>
#include <common/FileUtil.hpp>
#include <common/Log.hpp>
#include <common/Prefs.hpp>
#include <common/VersionSettings.hpp>
#include <common/RecoveredDocuments.hpp>
#include <COKit/COKit.hxx>
#include <qt/qt.hpp>
#include <Poco/URI.h>
#include <Poco/Path.h>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTimer>

constexpr const char* SERVICE_NAME = "com.collaboraoffice.Office";
constexpr const char* OBJECT_PATH = "/com/collaboraoffice/Office";

namespace coda
{
    std::string hostDisplayUriForPath(const QString& path)
    {
        const std::optional<std::string> hostPath =
            FileUtil::portalHostPath(QFile::encodeName(path).toStdString());
        if (!hostPath)
            return {};

        return Poco::URI(Poco::Path(*hostPath)).toString();
    }

    bool openFiles(const QStringList& files, const QStringList& displayUris)
    {
        if (files.isEmpty())
            return false;

        bool opened = false;
        QStringList missingFiles;
        TabbedWindow* tw = nullptr;
        for (int i = 0; i < files.size(); ++i)
        {
            const QString& file = files[i];
            if (!QFileInfo::exists(file))
            {
                missingFiles << file;
                continue;
            }

            Poco::URI fileURL(Poco::Path(file.toStdString()));

            // A template opens as a new document based on it, unless the whole
            // app is forced read-only, in which case there is nothing to save
            // and we just open the template itself for viewing.
            if (WebView::isTemplate(file.toStdString())
                && !CODAConfig::instance().isForcedReadOnly())
            {
                WebView* templateDocument =
                    WebView::openTemplateAsNewDocument(Application::getProfile(), fileURL);
                if (!templateDocument)
                {
                    QMessageBox::warning(
                        nullptr, QObject::tr("Template Error"),
                        QObject::tr("Could not create a new document from this template."));
                }
                else
                {
                    opened = true;
                }
                // A template is a source to start from, not a document the user
                // edited, so it does not belong in the recent files list.
                continue;
            }

            // if document is already open, just activate it
            WebView* existingDocument = WebView::findOpenDocument(fileURL);
            if (existingDocument)
            {
                existingDocument->activateWindow();
                opened = true;
                continue;
            }

            if (!tw)
                tw = TabbedWindow::getOrCreate(Application::getProfile());
            tw->openFile(fileURL);
            opened = true;

            QFileInfo fileInfo(file);
            Poco::URI uri(Poco::Path(fileInfo.absoluteFilePath().toStdString()));
            const QString displayUri = i < displayUris.size() ? displayUris[i] : QString();
            Application::getRecentFiles().add(uri.toString(), displayUri.toStdString());
            Application::addToDesktopRecentFiles(fileInfo.absoluteFilePath());
        }
        if (tw)
            surfaceWindow(tw);

        if (!missingFiles.isEmpty())
        {
            const QString message =
                missingFiles.size() == 1
                    ? QObject::tr("The file %1 does not exist.").arg(missingFiles.first())
                    : QObject::tr("These files do not exist:\n%1")
                          .arg(missingFiles.join(QLatin1Char('\n')));
            QMessageBox::warning(nullptr, QObject::tr("File Not Found"), message);
        }
        return opened;
    }

    bool openRecoveredFiles(const std::vector<RecoveredDocuments::Document>& documents)
    {
        TabbedWindow* tw = nullptr;
        for (const RecoveredDocuments::Document& document : documents)
        {
            // A draft opens with the other drafts, and loads from its copy there.
            const std::string path = RecoveredDocuments::loadPath(document);
            if (drafts::contains(path))
                continue;
            if (!tw)
                tw = TabbedWindow::getOrCreate(Application::getProfile());
            tw->openFile(Poco::URI(Poco::Path(path)));
        }
        if (!tw)
            return false;
        surfaceWindow(tw);
        return true;
    }

    bool openNewDocument(const std::string& templateType, const std::string& templatePath,
                         const std::string& basename)
    {
        QString path = WebView::createNewDocumentFile(templateType, templatePath, basename);
        if (path.isEmpty())
        {
            LOG_ERR("Failed to create new " << templateType << " document");
            QMessageBox::warning(nullptr, QObject::tr("New Document Error"),
                                 QObject::tr("Could not create a new document."));
            return false;
        }
        Poco::URI newDocumentURI(Poco::Path(path.toStdString()));
        TabbedWindow* tw = TabbedWindow::getOrCreate(Application::getProfile());
        // A draft enters the recent files list only after its first Save As.
        tw->manager()->addDocumentTab(newDocumentURI, /*asDraft*/ true);
        return true;
    }

    bool recoverDrafts()
    {
        const std::vector<std::string> leftovers = drafts::leftovers();
        if (leftovers.empty())
            return false;

        TabbedWindow* tw = TabbedWindow::getOrCreate(Application::getProfile());
        for (const std::string& path : leftovers)
        {
            Poco::URI draftURI{ Poco::Path(path) };
            tw->manager()->addDocumentTab(draftURI, /*asDraft*/ true, /*recoveredDraft*/ true);
        }
        surfaceWindow(tw);
        return true;
    }

    void initializeVersionStore()
    {
        const QString appData =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        std::vector<std::string> excluded;
        excluded.push_back(Bridge::remoteCopyPathPrefix().toStdString());
        excluded.push_back(getDataDir());

        versioning::initializeForApp(appData.toStdString(), Application::getPrefs(),
                                     std::move(excluded), drafts::directory());
    }

    void openDraftCopy(const QString& path)
    {
        TabbedWindow* tw = TabbedWindow::getOrCreate(Application::getProfile());
        Poco::URI uri(Poco::Path(path.toStdString()));
        tw->manager()->addDocumentTab(uri, /*asDraft*/ true);
        surfaceWindow(tw);
    }
}

DBusService::DBusService(QObject* parent)
    : QObject(parent)
{
}

DBusService::~DBusService()
{
    QDBusConnection sessionBus = QDBusConnection::sessionBus();

    // Unregister the object first
    sessionBus.unregisterObject(OBJECT_PATH);

    // Then unregister the service name
    sessionBus.unregisterService(SERVICE_NAME);
}

void DBusService::openFiles(const QStringList& files)
{
    // The D-Bus reply goes out before the files open. coda::openFiles can show a modal message,
    // and the reply reaches the caller at once all the same, well within the D-Bus timeout.
    QTimer::singleShot(0, this, [files]() { coda::openFiles(files); });
}

void DBusService::openNewDocument(const QString& templateType)
{
    coda::openNewDocument(templateType.toStdString(), {}, {});
}

void DBusService::activate()
{
    if (auto instance = WebView::getAllInstances().front())
        instance->activateWindow();
}

bool DBusService::tryForwardToExistingInstance(const QStringList& files, const QString& templateType)
{
    QDBusConnection sessionBus = QDBusConnection::sessionBus();

    if (!sessionBus.interface()->isServiceRegistered(SERVICE_NAME))
    {
        // no existing instance
        return false;
    }

    QDBusMessage dbusMessage;
    if (!files.isEmpty())
    {
        dbusMessage = QDBusMessage::createMethodCall(SERVICE_NAME, OBJECT_PATH, SERVICE_NAME, "openFiles");
        dbusMessage.setArguments(QVariantList{ files });
    }
    else if (!templateType.isEmpty())
    {
        dbusMessage = QDBusMessage::createMethodCall(SERVICE_NAME, OBJECT_PATH, SERVICE_NAME, "openNewDocument");
        dbusMessage.setArguments(QVariantList{ templateType });
    }
    else
    {
        dbusMessage = QDBusMessage::createMethodCall(SERVICE_NAME, OBJECT_PATH, SERVICE_NAME, "activate");
    }

    QDBusReply<void> reply = sessionBus.call(dbusMessage);
    if (!reply.isValid())
    {
        LOG_ERR("DBus call failed: " << reply.error().message().toStdString());
        return false;
    }

    return true;
}

bool DBusService::registerService(DBusService* service)
{
    QDBusConnection sessionBus = QDBusConnection::sessionBus();

    if (!sessionBus.registerService(SERVICE_NAME))
    {
        LOG_ERR("Failed to register DBus service: " << sessionBus.lastError().message().toStdString());
        return false;
    }

    if (!sessionBus.registerObject(OBJECT_PATH, service, QDBusConnection::ExportAllSlots))
    {
        LOG_ERR("Failed to register DBus object: " << sessionBus.lastError().message().toStdString());
        return false;
    }

    return true;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */

