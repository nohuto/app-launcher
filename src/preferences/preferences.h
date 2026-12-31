// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <win32ui/theme/palette.h>

#include <windows.h>

#include <functional>
#include <string>
#include <string_view>

namespace app_launcher
{

struct Hotkey
{
    UINT modifiers = 0;
    UINT key = 0;
};

struct Preferences
{
    Hotkey hotkey;
    std::wstring hotkey_text;
    bool disable_in_fullscreen = true;
    win32ui::ThemeMode theme = win32ui::ThemeMode::kSystem;
    std::wstring theme_preset;
    std::wstring font_face; // empty and 0 for the ones from Windows
    int font_size = 0;
    int font_weight = FW_NORMAL;
    bool font_italic = false;
    bool history = false;
    bool history_list = true;
    uint64_t history_count = 3;
    bool auto_check_updates = false;
    bool data_next_to_exe = true; // only used by portable copies
};

inline constexpr int kMaxFontSize = 72;

inline constexpr wchar_t kPreferencesFile[] = L"preferences.json";
inline constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\489be660-9779-4a50-b989-f72ac01b18a8_is1";

// portable is empty when the data cant be next to the exe
DWORD DataDirectory(std::wstring* path, std::wstring* portable);

bool ParseHotkey(std::wstring_view text, Hotkey* hotkey);

Preferences LoadPreferences(const std::wstring& path, std::wstring* error);
// leaves a file with an error untouched
bool ChangePreferences(const std::wstring& path, const std::function<void(Preferences& preferences)>& change, std::wstring* error);

LOGFONTW PreferredFont(const Preferences& preferences);
void ApplyFont(const Preferences& preferences);

bool StartsWithWindows();
DWORD SetStartWithWindows(bool enabled);

} // namespace app_launcher
