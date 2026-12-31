// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "helper/helper_process.h"

#include <win32ui/system/paths.h>
#include <win32ui/system/process_launch.h>

namespace app_launcher
{

DWORD HelperProcess::Start(std::initializer_list<std::wstring_view> arguments)
{
    process_.reset();
    const std::wstring exe = win32ui::ModulePath();
    if (exe.empty())
    {
        return GetLastError();
    }
    std::wstring command;
    win32ui::AppendArgument(&command, exe);
    for (const auto argument : arguments)
    {
        win32ui::AppendArgument(&command, argument);
    }
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
    {
        return GetLastError();
    }
    const win32ui::UniqueHandle thread(process.hThread);
    process_.reset(process.hProcess);
    return ERROR_SUCCESS;
}

DWORD HelperProcess::TakeResult() noexcept
{
    DWORD result = 0;
    if (!GetExitCodeProcess(handle(), &result))
    {
        result = GetLastError();
    }
    process_.reset();
    return result;
}

} // namespace app_launcher
