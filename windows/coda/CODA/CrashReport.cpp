// -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*-
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <config.h>

#include "CrashReport.hpp"

#include <csignal>
#include <cwchar>
#include <filesystem>
#include <system_error>

#include <Windows.h>
#include <dbghelp.h>

namespace
{
// Filled in at install time: nothing has to be allocated while the process is crashing.
wchar_t dumpDirectory[MAX_PATH];
volatile LONG dumpWritten = 0;

void writeDump(EXCEPTION_POINTERS* exceptionPointers)
{
    // one dump per process: a crash while writing the dump must not start another one
    if (InterlockedExchange(&dumpWritten, 1) != 0)
        return;

    SYSTEMTIME now;
    GetSystemTime(&now);
    wchar_t path[MAX_PATH + 64];
    swprintf(path, sizeof(path) / sizeof(path[0]), L"%s\\%04u%02u%02u-%02u%02u%02u-%lu.dmp",
             dumpDirectory, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
             GetCurrentProcessId());

    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;

    MINIDUMP_EXCEPTION_INFORMATION exceptionInfo;
    exceptionInfo.ThreadId = GetCurrentThreadId();
    exceptionInfo.ExceptionPointers = exceptionPointers;
    exceptionInfo.ClientPointers = FALSE;

    // The stacks of all threads, what they point to, and the module list: a few MB.
    const MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory
                                                          | MiniDumpWithThreadInfo
                                                          | MiniDumpWithUnloadedModules);
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                      exceptionPointers ? &exceptionInfo : nullptr, nullptr, nullptr);
    CloseHandle(file);
}

LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS* exceptionPointers)
{
    writeDump(exceptionPointers);
    // Windows Error Reporting comes next
    return EXCEPTION_CONTINUE_SEARCH;
}

void __cdecl abortHandler(int /*signal*/)
{
    // abort() fails fast, past the exception filters: write the dump here. When this returns,
    // abort() goes on to Windows Error Reporting.
    CONTEXT context = {};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD record = {};
    record.ExceptionCode = 0x40000015; // STATUS_FATAL_APP_EXIT
#if defined(_M_ARM64)
    record.ExceptionAddress = reinterpret_cast<PVOID>(context.Pc);
#else
    record.ExceptionAddress = reinterpret_cast<PVOID>(context.Rip);
#endif
    EXCEPTION_POINTERS pointers = { &record, &context };
    writeDump(&pointers);
}
}

void CrashReport::install(const std::wstring& dumpDir)
{
    std::error_code ec;
    std::filesystem::create_directories(dumpDir, ec);
    wcsncpy_s(dumpDirectory, dumpDir.c_str(), _TRUNCATE);

    SetUnhandledExceptionFilter(unhandledExceptionFilter);
    std::signal(SIGABRT, abortHandler);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
