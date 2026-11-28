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
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
