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

#include <QObject>
#include <QStringList>
#include <QString>

#include <string>
#include <vector>

namespace RecoveredDocuments { struct Document; }

namespace coda
{
    // displayUris are used in a flatpak sandbox which contains real host locations. A file that
    // does not exist gets a message and no tab. Returns whether a document opened or was shown.
    bool openFiles(const QStringList& files, const QStringList& displayUris = {});
    // Opens the documents of the last crash as tabs, each from its recovered copy if it has one,
    // otherwise from its own file. A draft gets no tab here. Returns whether a tab opened.
    bool openRecoveredFiles(const std::vector<RecoveredDocuments::Document>& documents);
    // Creates the document file, then opens it as a tab. Returns false (and
    // opens no window) if the file could not be created.
    bool openNewDocument(const std::string& templateType, const std::string& templatePath,
                         const std::string& basename);

    // Returns the host filepath for sandboxed filepaths
    std::string hostDisplayUriForPath(const QString& path);

    // Reopen every draft left behind by an unexpected exit as a draft tab.
    // Call after drafts::deleteMarked(). Returns whether anything was
    // recovered.
    bool recoverDrafts();

    // Call at startup before any document opens. Retention pruning and
    // the orphan sweep run here because nothing runs after Util::forcedExit.
    void initializeVersionStore();

    void openDraftCopy(const QString& path);
}

class DBusService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.collaboraoffice.Office")

public:
    explicit DBusService(QObject* parent = nullptr);
    ~DBusService();

    static bool tryForwardToExistingInstance(const QStringList& files, const QString& templateType);
    static bool registerService(DBusService* service);

public slots:
    void openFiles(const QStringList& files);
    void openNewDocument(const QString& templateType);
    void activate();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */

