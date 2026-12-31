// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace app_launcher
{

// times are Unix seconds
class LaunchHistory
{
  public:
    DWORD Load(std::wstring path);
    DWORD Record(std::wstring_view app_id, uint64_t now);
    // smaller than the steps between kinds of matches, so history cant beat a better kind
    static constexpr int kMaxWeight = 127;
    int Weight(std::wstring_view app_id, uint64_t now) const noexcept;

  private:
    struct Launches
    {
        std::wstring app_id;
        uint32_t count = 0;
        uint64_t last = 0;
    };

    std::wstring path_;
    bool unread_ = false;
    std::vector<Launches> apps_;
};

} // namespace app_launcher
