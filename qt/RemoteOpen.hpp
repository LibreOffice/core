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

#include <QString>

class QByteArray;
class QWebEngineUrlRequestJob;
class QWidget;
class QWebEngineProfile;

namespace coda
{

/// Takes a message that an editor frame sent to coollocal://message, from the origin of the frame
/// given that session, and replies to job or fails it.
void receiveEditorFrameMessage(QWebEngineUrlRequestJob* job, const QString& session,
                               const QString& kind, const QByteArray& message);

/// Closes the windows of the cloud account, with their sign-in windows. Returns false, and closes
/// none, when one shows a document or holds edits that are not saved.
bool closeAccountWindows(const QString& accountId);

/// Opens the integrator at serverUrl in a window on pickerProfile. A document opened there loads
/// the COOL server's editor in the integrator's frame, as in a browser. accountId is the id of the
/// cloud account, or empty for a window that belongs to no account.
void openRemoteFile(const QString& serverUrl, QWidget* parent, QWebEngineProfile* profile,
                    QWebEngineProfile* pickerProfile, const QString& accountId);

} // namespace coda

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
