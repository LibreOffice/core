// -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*-
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <config.h>
#include <config_version.h>

#include "CrashReport.hpp"

#include <algorithm>
#include <csignal>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <Windows.h>
#include <appmodel.h>
#include <dbghelp.h>
#include <roapi.h>
#include <winhttp.h>
#include <windows.applicationmodel.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

#include <Poco/JSON/Object.h>

#include <common/Log.hpp>
#include <common/Util.hpp>

// Where the "closed unexpectedly" prompt sends a dump. A branded build can define another one, or
// an empty one for no sending; administrators switch sending off with the "Send crash reports"
// policy.
#ifndef CODA_CRASHREPORT_URL
#define CODA_CRASHREPORT_URL L"https://support.collaboraoffice.com/crashreport/submit/"
#endif

namespace
{
// Filled in at install time: nothing has to be allocated while the process is crashing.
wchar_t dumpDirectory[MAX_PATH];
volatile LONG dumpWritten = 0;

// The same, for the code that runs when nothing is crashing.
std::wstring dumpDir;

// How many handled dumps are kept for the support to ask for.
constexpr size_t KeepHandled = 5;

// The dump is written by a thread started at install time, as Breakpad does: the crashing thread
// may have run out of stack or hold the heap lock. It hands over what it knows and waits.
HANDLE dumpRequested = nullptr;
HANDLE dumpDone = nullptr;
EXCEPTION_POINTERS* requestedPointers = nullptr;
DWORD requestedThreadId = 0;

void writeDumpNow(EXCEPTION_POINTERS* exceptionPointers, DWORD crashedThreadId)
{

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
    exceptionInfo.ThreadId = crashedThreadId;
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

DWORD WINAPI dumpThread(LPVOID /*parameter*/)
{
    WaitForSingleObject(dumpRequested, INFINITE);
    writeDumpNow(requestedPointers, requestedThreadId);
    SetEvent(dumpDone);
    return 0;
}

void writeDump(EXCEPTION_POINTERS* exceptionPointers)
{
    // one dump per process: a crash while writing the dump must not start another one
    if (InterlockedExchange(&dumpWritten, 1) != 0)
        return;

    if (dumpRequested && dumpDone)
    {
        requestedPointers = exceptionPointers;
        requestedThreadId = GetCurrentThreadId();
        SetEvent(dumpRequested);
        // A minidump of a large process takes a few seconds; do not hang for ever.
        WaitForSingleObject(dumpDone, 60000);
        return;
    }
    writeDumpNow(exceptionPointers, GetCurrentThreadId());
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

/// The dumps in a directory, oldest first.
std::vector<std::filesystem::path> dumpsIn(const std::filesystem::path& directory)
{
    std::vector<std::filesystem::path> dumps;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(directory, ec), end; !ec && it != end;
         it.increment(ec))
    {
        if (it->is_regular_file(ec) && it->path().extension() == L".dmp")
            dumps.push_back(it->path());
    }
    std::sort(dumps.begin(), dumps.end(),
              [](const std::filesystem::path& a, const std::filesystem::path& b)
              {
                  std::error_code ignored;
                  return std::filesystem::last_write_time(a, ignored)
                         < std::filesystem::last_write_time(b, ignored);
              });
    return dumps;
}

/// When the dump was written, in local time.
SYSTEMTIME dumpTime(const std::wstring& path)
{
    SYSTEMTIME local = {};
    WIN32_FILE_ATTRIBUTE_DATA attributes;
    SYSTEMTIME utc;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes)
        && FileTimeToSystemTime(&attributes.ftLastWriteTime, &utc))
        SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
    return local;
}

/// The version of the package (as Partner Center knows it), or the product version when the app
/// does not run from a package.
std::string appVersion()
{
    UINT32 length = 0;
    if (GetCurrentPackageId(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER)
    {
        std::vector<BYTE> buffer(length);
        if (GetCurrentPackageId(&length, buffer.data()) == ERROR_SUCCESS)
        {
            const PACKAGE_ID* id = reinterpret_cast<const PACKAGE_ID*>(buffer.data());
            return std::to_string(id->version.Major) + '.' + std::to_string(id->version.Minor)
                   + '.' + std::to_string(id->version.Build) + '.'
                   + std::to_string(id->version.Revision);
        }
    }
    return Util::getCoolVersion();
}

/// Whether the "Send crash reports" policy allows sending: the CrashReport property of the Group
/// Policy template (Collabora-Office.admx), machine before user. Without a policy it is allowed.
bool policyAllowsSending()
{
    const wchar_t key[]
        = L"SOFTWARE\\Policies\\LibreOffice\\org.openoffice.Office.Common\\Misc\\CrashReport";
    for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
    {
        wchar_t value[16];
        DWORD size = sizeof(value);
        if (RegGetValueW(root, key, L"Value", RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS)
            return _wcsicmp(value, L"false") != 0;
    }
    return true;
}

/// The crash report server, empty when sending is not allowed.
std::wstring uploadUrl() { return policyAllowsSending() ? CODA_CRASHREPORT_URL : L""; }

/// Closes a WinHTTP handle when it goes out of scope.
struct InternetHandle
{
    HINTERNET handle;
    explicit InternetHandle(HINTERNET h)
        : handle(h)
    {
    }
    ~InternetHandle()
    {
        if (handle)
            WinHttpCloseHandle(handle);
    }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;
};

std::string formPart(const std::string& boundary, const std::string& name,
                     const std::string& value)
{
    return "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n"
           + value + "\r\n";
}
}

void CrashReport::install(const std::wstring& directory)
{
    dumpDir = directory;
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    wcsncpy_s(dumpDirectory, directory.c_str(), _TRUNCATE);

    dumpRequested = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    dumpDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE thread = (dumpRequested && dumpDone)
                        ? CreateThread(nullptr, 0, dumpThread, nullptr, 0, nullptr)
                        : nullptr;
    if (thread)
        CloseHandle(thread);
    else
    {
        // the crashing thread writes the dump itself then
        LOG_WRN("Could not start the crash dump thread");
        if (dumpRequested)
            CloseHandle(dumpRequested);
        if (dumpDone)
            CloseHandle(dumpDone);
        dumpRequested = dumpDone = nullptr;
    }

    SetUnhandledExceptionFilter(unhandledExceptionFilter);
    std::signal(SIGABRT, abortHandler);
}

CrashReport::Pending CrashReport::takePending()
{
    Pending pending;
    static bool taken = false;
    if (taken || dumpDir.empty())
        return pending;
    taken = true;

    std::vector<std::filesystem::path> dumps = dumpsIn(dumpDir);
    if (dumps.empty())
        return pending;

    // Several crashes since the last prompt: ask about the newest one.
    const std::wstring newest = dumps.back().wstring();
    dumps.pop_back();
    for (const std::filesystem::path& older : dumps)
        markHandled(older.wstring());

    std::error_code ec;
    if (isStorePackage() || std::filesystem::exists(std::filesystem::path(dumpDir) / L"dont-ask", ec))
    {
        LOG_INF("Crash dump " << Util::wide_string_to_string(newest) << " kept, no prompt");
        markHandled(newest);
        return pending;
    }

    const SYSTEMTIME time = dumpTime(newest);
    char text[32];
    snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u", time.wYear, time.wMonth, time.wDay,
             time.wHour, time.wMinute);

    pending.dumpPath = newest;
    pending.crashTime = text;
    pending.canSend = !uploadUrl().empty();
    return pending;
}

bool CrashReport::send(const std::wstring& dumpPath, std::string& crashIdOrError)
{
    const std::wstring url = uploadUrl();
    if (url.empty())
    {
        crashIdOrError = "Sending crash reports is switched off.";
        return false;
    }

    std::ifstream file(std::filesystem::path(dumpPath), std::ios::binary);
    const std::string dump((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (dump.empty())
    {
        crashIdOrError = "The crash report could not be read.";
        return false;
    }

    // The crash report server files the report by Product. ProductName is the name of the app as
    // the user sees it, which is different in a branded build.
    Poco::JSON::Object::Ptr additional = new Poco::JSON::Object();
    additional->set("ProductName", COOLWSD_PRODUCT_NAME);
    additional->set("Product", "coda");
    additional->set("Platform", "Windows");
    additional->set("CoolVersion", Util::getCoolVersion());
    additional->set("GitHash", Util::getCoolVersionHash());
    std::ostringstream additionalJson;
    additional->stringify(additionalJson);

    const std::string boundary = "CODACrashReport" + std::to_string(GetTickCount64());
    std::string body = formPart(boundary, "Version", appVersion())
                       + formPart(boundary, "AdditionalData", additionalJson.str());
    body += "--" + boundary
            + "\r\nContent-Disposition: form-data; name=\"upload_file_minidump\"; "
              "filename=\"crash.dmp\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    body += dump;
    body += "\r\n--" + boundary + "--\r\n";

    wchar_t host[256];
    wchar_t path[2048];
    URL_COMPONENTS components = {};
    components.dwStructSize = sizeof(components);
    components.lpszHostName = host;
    components.dwHostNameLength = sizeof(host) / sizeof(host[0]);
    components.lpszUrlPath = path;
    components.dwUrlPathLength = sizeof(path) / sizeof(path[0]);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components))
    {
        crashIdOrError = "The address of the crash report server is not valid.";
        return false;
    }

    InternetHandle session(WinHttpOpen(L"CollaboraOffice-CrashReporter/1.0 (Windows)",
                                       WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                       WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.handle)
    {
        crashIdOrError = "WinHttpOpen failed.";
        return false;
    }
    WinHttpSetTimeouts(session.handle, 15000, 15000, 60000, 60000);
    InternetHandle connection(WinHttpConnect(session.handle, host, components.nPort, 0));
    InternetHandle request(connection.handle
                               ? WinHttpOpenRequest(connection.handle, L"POST", path, nullptr,
                                                    WINHTTP_NO_REFERER,
                                                    WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                    components.nScheme == INTERNET_SCHEME_HTTPS
                                                        ? WINHTTP_FLAG_SECURE
                                                        : 0)
                               : nullptr);
    const std::wstring headers = L"Content-Type: multipart/form-data; boundary="
                                 + Util::string_to_wide_string(boundary);
    if (!request.handle
        || !WinHttpSendRequest(request.handle, headers.c_str(), static_cast<DWORD>(-1L),
                               body.data(), static_cast<DWORD>(body.size()),
                               static_cast<DWORD>(body.size()), 0)
        || !WinHttpReceiveResponse(request.handle, nullptr))
    {
        crashIdOrError = "The crash report server could not be reached (error "
                         + std::to_string(GetLastError()) + ").";
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                        WINHTTP_NO_HEADER_INDEX);

    std::string response;
    DWORD available = 0;
    while (WinHttpQueryDataAvailable(request.handle, &available) && available > 0
           && response.size() < 65536)
    {
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request.handle, chunk.data(), available, &read) || read == 0)
            break;
        response.append(chunk.data(), read);
    }

    // The server answers "Crash-ID=<uuid>".
    const std::string prefix = "Crash-ID=";
    if (status == 200 && response.starts_with(prefix))
    {
        crashIdOrError = response.substr(prefix.size());
        while (!crashIdOrError.empty()
               && (crashIdOrError.back() == '\n' || crashIdOrError.back() == '\r'))
            crashIdOrError.pop_back();
        LOG_INF("Crash report sent, crash ID " << crashIdOrError);
        return true;
    }

    crashIdOrError = "The crash report server answered " + std::to_string(status) + '.';
    LOG_WRN("Sending the crash report failed: HTTP " << status << ' ' << response.substr(0, 200));
    return false;
}

void CrashReport::markHandled(const std::wstring& dumpPath)
{
    const std::filesystem::path handled = std::filesystem::path(dumpDir) / L"handled";
    std::error_code ec;
    std::filesystem::create_directories(handled, ec);
    const std::filesystem::path source(dumpPath);
    std::filesystem::rename(source, handled / source.filename(), ec);

    std::vector<std::filesystem::path> kept = dumpsIn(handled);
    while (kept.size() > KeepHandled)
    {
        std::filesystem::remove(kept.front(), ec);
        kept.erase(kept.begin());
    }
}

void CrashReport::setDontAsk()
{
    std::ofstream(std::filesystem::path(dumpDir) / L"dont-ask");
}

bool CrashReport::isStorePackage()
{
    using namespace ABI::Windows::ApplicationModel;
    Microsoft::WRL::ComPtr<IPackageStatics> statics;
    if (FAILED(RoGetActivationFactory(
            Microsoft::WRL::Wrappers::HStringReference(RuntimeClass_Windows_ApplicationModel_Package)
                .Get(),
            IID_PPV_ARGS(&statics))))
        return false;

    // fails when the app does not run from a package
    Microsoft::WRL::ComPtr<IPackage> package;
    if (FAILED(statics->get_Current(&package)) || !package)
        return false;

    Microsoft::WRL::ComPtr<IPackage4> package4;
    PackageSignatureKind kind = PackageSignatureKind_None;
    if (FAILED(package.As(&package4)) || FAILED(package4->get_SignatureKind(&kind)))
        return false;
    return kind == PackageSignatureKind_Store;
}

std::wstring CrashReport::copyFileName(const std::wstring& dumpPath)
{
    const SYSTEMTIME time = dumpTime(dumpPath);
    wchar_t date[16];
    swprintf(date, sizeof(date) / sizeof(date[0]), L"%04u-%02u-%02u", time.wYear, time.wMonth,
             time.wDay);
    return L"CollaboraOffice-" + Util::string_to_wide_string(appVersion()) + L"-crash-" + date
           + L".dmp";
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
