// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

#include <string>
#include <string_view>

namespace app_launcher
{

// loads shell32, so only the helper may call this
DWORD ShowDialog(std::wstring_view verb, const std::wstring& preferences_path, const std::wstring& presets_path);

} // namespace app_launcher
