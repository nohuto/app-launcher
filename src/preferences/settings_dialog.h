// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

#include <string>

namespace app_launcher
{

enum class SettingsDialog
{
    kThemePresets,
    kFont,
};

// loads shell32, so only the helper may call this
DWORD ShowSettingsDialog(SettingsDialog dialog, const std::wstring& preferences_path, const std::wstring& presets_path);

} // namespace app_launcher
