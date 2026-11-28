// -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*-
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <string>

namespace CrashReport
{
/// Write a minidump of a crash into dumpDir, then leave the crash to Windows Error Reporting,
/// which reports crashes of the Store package to Partner Center. Windows Error Reporting itself
/// keeps a dump only when Microsoft asks for one, so the app writes its own for the
/// "closed unexpectedly" prompt on the next start.
///
/// Call early, before COKit starts: COKit installs its own exception filter and passes crashes
/// on to the one that was there before it.
void install(const std::wstring& dumpDir);

/// What the prompt on the next start needs to know.
struct Pending
{
    /// The dump of the last crash, empty when there is nothing to ask about.
    std::wstring dumpPath;
    /// When it crashed, as "YYYY-MM-DD HH:MM" in local time.
    std::string crashTime;
    /// Whether the dump can be sent to the crash report server.
    bool canSend = false;
};

/// The crash to ask the user about, once per run. Nothing in the Store package (its crashes go to
/// Partner Center) or when the user asked not to be asked again; the dumps are kept anyway.
Pending takePending();

/// Send the dump to the crash report server. On success crashIdOrError is the crash ID the user
/// can give to the support, otherwise the reason it failed.
bool send(const std::wstring& dumpPath, std::string& crashIdOrError);

/// The user has decided about the dump: keep it with the handled ones (the newest few).
void markHandled(const std::wstring& dumpPath);

/// No more prompts on this computer (dumps are still written for the support).
void setDontAsk();

/// Whether this is the Store package, by the signature of the package.
bool isStorePackage();

/// The file name to propose for a saved copy, with version and date.
std::wstring copyFileName(const std::wstring& dumpPath);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
