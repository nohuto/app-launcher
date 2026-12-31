// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

namespace app_launcher
{

enum class MenuCommand
{
    kNone,
    kCut,
    kCopy,
    kPaste,
    kSelectAll,
    kSystemTheme,
    kLightTheme,
    kDarkTheme,
    kCustomTheme,
    kThemePresets,
    kFont,
    kKeepHistory,
    kListHistory,
    kClearHistory,
    kDisableInFullscreen,
    kStartup,
    kDataNextToExe,
    kPreferences,
    kCheckUpdates,
    kAutoCheckUpdates,
    kAbout,
    kExit,
    kLaunch,
    kLaunchElevated,
    kShowFile,
};

struct SearchMenuState
{
    bool settings_dialog;
    bool keeps_history;
    bool lists_history;
    bool has_history;
    bool disable_in_fullscreen;
    bool startup;
    bool portable;
    bool data_next_to_exe;
    bool auto_check_updates;
};

MenuCommand TrackSearchMenu(HWND owner, HWND query, POINT screen, const SearchMenuState& state);
MenuCommand TrackResultMenu(HWND owner, POINT screen, bool has_file);

} // namespace app_launcher
