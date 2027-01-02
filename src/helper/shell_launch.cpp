// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "helper/shell_launch.h"

#include "catalog/apps_folder.h"
#include "preferences/settings_dialog.h"

#include <win32ui/system/error_text.h>
#include <win32ui/system/paths.h>
#include <win32ui/system/process_launch.h>
#include <win32ui/system/strings.h>

#include <shellapi.h>
#include <shlobj.h>
#include <propkey.h>
#include <userenv.h>

#include <algorithm>

namespace app_launcher
{

namespace
{

DWORD ShowFile(IShellItem2* app)
{
    win32ui::UniqueCoTask<PWSTR> path;
    if (FAILED(app->GetString(PKEY_Link_TargetParsingPath, path.put())) || !path || !*path.get() || !win32ui::IsFile(path.get()))
    {
        return ERROR_NOT_SUPPORTED;
    }
    win32ui::UniqueCoTask<PIDLIST_ABSOLUTE> target;
    const HRESULT hr = SHParseDisplayName(path.get(), nullptr, target.put(), 0, nullptr);
    if (FAILED(hr))
    {
        return win32ui::Win32FromHResult(hr);
    }
    return win32ui::Win32FromHResult(SHOpenFolderAndSelectItems(target.get(), 0, nullptr, 0));
}

// the one from the start of the launcher misses later changes, for example to PATH
void UpdateEnvironment()
{
    win32ui::UniqueHandle token;
    win32ui::UniqueNative<LPVOID, DestroyEnvironmentBlock> block;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, token.put()) && CreateEnvironmentBlock(block.put(), token.get(), FALSE))
    {
        SetEnvironmentStringsW(static_cast<LPWCH>(block.get()));
    }
}

DWORD InvokeApp(std::wstring_view verb, const wchar_t* id)
{
    win32ui::UniqueCom<IShellItem> folder;
    win32ui::UniqueCom<IShellItem2> app;
    HRESULT hr = SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(folder.put()));
    if (SUCCEEDED(hr))
    {
        hr = SHCreateItemFromRelativeName(folder.get(), id, nullptr, IID_PPV_ARGS(app.put()));
    }
    if (FAILED(hr))
    {
        return win32ui::Win32FromHResult(hr);
    }
    if (verb == kShowAppFile)
    {
        return ShowFile(app.get());
    }

    // starting the target instead would lose the arguments of the shortcut
    win32ui::UniqueCoTask<PIDLIST_ABSOLUTE> item;
    hr = SHGetIDListFromObject(app.get(), item.put());
    if (FAILED(hr))
    {
        return win32ui::Win32FromHResult(hr);
    }
    SHELLEXECUTEINFOW info = {sizeof(info)};
    info.fMask = SEE_MASK_INVOKEIDLIST | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.lpVerb = verb == kLaunchElevated ? L"runas" : nullptr;
    info.lpIDList = item.get();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info) ? ERROR_SUCCESS : GetLastError();
}

DWORD RefreshCatalog(std::span<const std::wstring> args)
{
    const auto pixels = win32ui::ParseUnsigned(args[0]);
    if (!pixels || *pixels > UINT32_MAX)
    {
        return ERROR_INVALID_PARAMETER;
    }
    const auto side = static_cast<uint32_t>(*pixels);
    CatalogFile known;
    if (args.size() == 3)
    {
        known.Open(args[2].c_str());
    }
    const auto entries = known.icon_pixels() == side ? known.entries() : std::span<const CatalogEntry>{};
    std::vector<InstalledApp> apps;
    if (const DWORD error = ListInstalledApps(side, entries, &apps))
    {
        return error;
    }
    if (!entries.empty() && std::ranges::equal(apps, entries, [](const InstalledApp& app, const CatalogEntry& entry) { return app.id == entry.id && app.name == entry.name && app.icon.size() == entry.icon.size(); }))
    {
        return ERROR_NO_WORK_DONE;
    }
    if (const DWORD error = WriteCatalog(args[1].c_str(), side, apps))
    {
        return error;
    }
    if (!entries.empty())
    {
        // the time says how old the oldest icons are
        WIN32_FILE_ATTRIBUTE_DATA data = {};
        const win32ui::UniqueFile file(CreateFileW(win32ui::ExtendedPath(args[1].c_str()).c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!file || !GetFileAttributesExW(args[2].c_str(), GetFileExInfoStandard, &data) || !SetFileTime(file.get(), nullptr, nullptr, &data.ftLastWriteTime))
        {
            return GetLastError();
        }
    }
    return ERROR_SUCCESS;
}

} // namespace

DWORD RunHelper()
{
    DWORD error = 0;
    const auto args = win32ui::CommandLineArgs(&error);
    if (error)
    {
        return error;
    }
    if (args.empty() || args.back().empty())
    {
        return ERROR_INVALID_PARAMETER;
    }
    const auto& verb = args[0];
    const bool refresh = verb == kRefreshCatalog && (args.size() == 3 || args.size() == 4);
    const bool dialog = args.size() == 3 && (verb == kEditThemes || verb == kChooseFont || verb == kCheckUpdates || verb == kCheckUpdatesSilent || verb == kAbout);
    const bool open = args.size() == 2 && (verb == kOpenFile || verb == kLaunchApp || verb == kLaunchElevated || verb == kShowAppFile);
    if (!refresh && !dialog && !open)
    {
        return ERROR_INVALID_PARAMETER;
    }
    const win32ui::ComInit com;
    if (!com.ok())
    {
        return ERROR_DLL_INIT_FAILED;
    }
    if (refresh)
    {
        return RefreshCatalog(std::span(args).subspan(1));
    }
    if (dialog)
    {
        return ShowDialog(verb, args[1], args[2]);
    }
    UpdateEnvironment();
    if (verb == kOpenFile)
    {
        return win32ui::LaunchProcess(nullptr, args[1].c_str(), nullptr);
    }
    return InvokeApp(verb, args[1].c_str());
}

} // namespace app_launcher
