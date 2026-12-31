// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <win32ui/handle_owner.h>

#include <windows.h>

#include <initializer_list>
#include <string_view>

namespace app_launcher
{

// shell calls leave threads behind, so they run in a second process of this exe
class HelperProcess
{
  public:
    // forgets a helper that is still running
    DWORD Start(std::initializer_list<std::wstring_view> arguments);
    // only once handle() is signaled
    DWORD TakeResult() noexcept;

    HANDLE handle() const noexcept
    {
        return process_.get();
    }

  private:
    win32ui::UniqueHandle process_;
};

} // namespace app_launcher
