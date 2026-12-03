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

#include <cwchar>
#include <optional>
#include <string>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <common/HyperlinkPolicy.hpp>
#include <common/Log.hpp>
#include <common/Util.hpp>

namespace
{
// https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation
constexpr std::size_t EXTENDED_MAX_PATH = 32767;

constexpr std::wstring_view REFUSED_EXTENSIONS =
    L".ADE;.ADP;.APK;.APPLICATION;.APPX;.APPXBUNDLE;.BAT;.CAB;.CHM;.CLASS;"
    L".CMD;.COM;.CPL;.DLL;.DMG;.EX;.EX_;.EXE;.GADGET;.HTA;.INF;.INS;.IPA;"
    L".ISO;.ISP;.JAR;.JS;.JSE;.LIB;.LNK;.MDE;.MSC;.MSH;.MSH1;.MSH2;.MSHXML;"
    L".MSH1XML;.MSH2XML;.MSI;.MSIX;.MSIXBUNDLE;.MSP;.MST;.NSH;.PIF;.PS1;"
    L".PS1XML;.PS2;.PS2XML;.PSC1;.PSC2;.PY;.REG;.SCF;.SCR;.SCT;.SHB;.SYS;"
    L".VB;.VBE;.VBS;.VXD;.WS;.WSC;.WSF;.WSH;";

/// Whether extension, without its dot, is in list, a ';' separated list of extensions that may
/// each start with a dot. Case is ignored.
bool isListed(std::wstring_view extension, std::wstring_view list)
{
    while (!list.empty())
    {
        const std::size_t end = list.find(L';');
        std::wstring_view entry = list.substr(0, end);
        if (entry.starts_with(L'.'))
            entry.remove_prefix(1);
        if (entry.size() == extension.size() &&
            _wcsnicmp(entry.data(), extension.data(), entry.size()) == 0)
            return true;
        if (end == std::wstring_view::npos)
            break;
        list.remove_prefix(end + 1);
    }
    return false;
}

std::wstring environmentPathExt()
{
    const DWORD size = GetEnvironmentVariableW(L"PATHEXT", nullptr, 0);
    if (size == 0)
        return std::wstring();
    std::wstring value(size, L'\0');
    value.resize(GetEnvironmentVariableW(L"PATHEXT", value.data(), size));
    return value;
}

std::optional<std::wstring> shortcutTarget(const std::wstring& path)
{
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    if (FAILED(
            CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
        return std::nullopt;
    Microsoft::WRL::ComPtr<IPersistFile> file;
    if (FAILED(link.As(&file)) || FAILED(file->Load(path.c_str(), STGM_READ)) ||
        FAILED(link->Resolve(nullptr, SLR_UPDATE | SLR_NO_UI)))
        return std::nullopt;
    std::wstring target(EXTENDED_MAX_PATH, L'\0');
    if (FAILED(
            link->GetPath(target.data(), static_cast<int>(target.size()), nullptr, SLGP_RAWPATH)))
        return std::nullopt;
    target.resize(std::wcslen(target.c_str()));
    return target;
}
std::optional<std::wstring> notOpened(const std::wstring& path)
{
    LOG_WRN("link: not opened: " << Util::wide_string_to_string(path));
    return std::nullopt;
}
} // namespace

namespace HyperlinkPolicy
{
std::optional<std::wstring> openableLocalFile(const std::wstring& path)
{
    if (path.size() >= EXTENDED_MAX_PATH)
        return notOpened(path);

    std::wstring resolved(path);
    for (int depth = 0;; ++depth)
    {
        resolved.resize(EXTENDED_MAX_PATH);
        if (!PathResolve(resolved.data(), nullptr, PRF_VERIFYEXISTS | PRF_REQUIREABSOLUTE))
            return notOpened(path);
        resolved.resize(std::wcslen(resolved.c_str()));

        if (SHGetFileInfoW(resolved.c_str(), 0, nullptr, 0, SHGFI_EXETYPE) != 0)
            return notOpened(path);

        SHFILEINFOW info;
        if (SHGetFileInfoW(resolved.c_str(), 0, &info, sizeof info, SHGFI_ATTRIBUTES) == 0)
            return notOpened(path);
        if ((info.dwAttributes & SFGAO_LINK) == 0)
            break;

        std::optional<std::wstring> target = shortcutTarget(resolved);
        if (!target)
            return notOpened(path);
        resolved = std::move(*target);

        // Shortcuts can form a cycle.
        if (depth == 30)
            return notOpened(path);
    }

    // The shell ignores trailing dots and spaces of a file name.
    while (resolved.ends_with(L'.') || resolved.ends_with(L' '))
        resolved.pop_back();

    const std::size_t dot = resolved.find_last_of(L'.');
    const std::size_t separator = resolved.find_last_of(L'\\');
    if (dot != std::wstring::npos && (separator == std::wstring::npos || dot > separator))
    {
        const std::wstring_view extension = std::wstring_view(resolved).substr(dot + 1);
        if (!extension.empty() &&
            (isListed(extension, environmentPathExt()) || isListed(extension, REFUSED_EXTENSIONS)))
            return notOpened(path);
    }

    return resolved;
}
} // namespace HyperlinkPolicy

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
