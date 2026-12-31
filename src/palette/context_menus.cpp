// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "palette/context_menus.h"

#include <win32ui/menu/popup_menu.h>
#include <win32ui/theme/palette.h>

namespace app_launcher
{

namespace
{

void Append(HMENU menu, MenuCommand command, const wchar_t* text, const wchar_t* shortcut = nullptr, bool enabled = true, bool checked = false)
{
    win32ui::AppendMenuItem(menu, (enabled ? MF_ENABLED : MF_GRAYED) | (checked ? MF_CHECKED : MF_UNCHECKED), static_cast<UINT_PTR>(command), text, shortcut);
}

void Separator(HMENU menu)
{
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
}

void AppendSubMenu(HMENU menu, HMENU child, const wchar_t* text)
{
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(child), text);
}

} // namespace

MenuCommand TrackSearchMenu(HWND owner, HWND query, POINT screen, const SearchMenuState& state)
{
    DWORD first = 0;
    DWORD last = 0;
    SendMessageW(query, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
    const HMENU menu = CreatePopupMenu();
    Append(menu, MenuCommand::kCut, L"Cu&t", L"Ctrl+X", first != last);
    Append(menu, MenuCommand::kCopy, L"&Copy", L"Ctrl+C", first != last);
    Append(menu, MenuCommand::kPaste, L"&Paste", L"Ctrl+V", IsClipboardFormatAvailable(CF_UNICODETEXT));
    Append(menu, MenuCommand::kSelectAll, L"Select &all", L"Ctrl+A", GetWindowTextLengthW(query) != 0);
    Separator(menu);

    const HMENU theme = CreatePopupMenu();
    constexpr const wchar_t* kThemes[] = {L"&System", L"&Light", L"&Dark", L"&Custom"};
    constexpr int kFirstTheme = static_cast<int>(MenuCommand::kSystemTheme);
    constexpr int kLastTheme = static_cast<int>(MenuCommand::kCustomTheme);
    for (int command = kFirstTheme; command <= kLastTheme; ++command)
    {
        win32ui::AppendRadioItem(theme, command, kThemes[command - kFirstTheme]);
    }
    CheckMenuRadioItem(theme, kFirstTheme, kLastTheme, kFirstTheme + static_cast<int>(win32ui::CurrentThemeMode()), MF_BYCOMMAND);
    Separator(theme);
    Append(theme, MenuCommand::kThemePresets, L"Theme &presets...", nullptr, !state.settings_dialog);
    AppendSubMenu(menu, theme, L"T&heme");
    Append(menu, MenuCommand::kFont, L"&Font...", nullptr, !state.settings_dialog);

    const HMENU history = CreatePopupMenu();
    Append(history, MenuCommand::kKeepHistory, L"&Keep history", nullptr, true, state.keeps_history);
    Append(history, MenuCommand::kListHistory, L"&Show while search box is empty", nullptr, state.keeps_history, state.lists_history);
    Append(history, MenuCommand::kClearHistory, L"&Clear history", nullptr, state.has_history);
    AppendSubMenu(menu, history, L"H&istory");

    Append(menu, MenuCommand::kDisableInFullscreen, L"Disable in f&ullscreen", nullptr, true, state.disable_in_fullscreen);
    Append(menu, MenuCommand::kStartup, L"&Start with Windows", nullptr, true, state.startup);
    if (state.portable)
    {
        Append(menu, MenuCommand::kDataNextToExe, L"Store &data next to AppLauncher", nullptr, !state.settings_dialog, state.data_next_to_exe);
    }
    Separator(menu);
    Append(menu, MenuCommand::kPreferences, L"P&references");

    const HMENU help = CreatePopupMenu();
    Append(help, MenuCommand::kCheckUpdates, L"Check &for updates", nullptr, !state.settings_dialog);
    Append(help, MenuCommand::kAutoCheckUpdates, L"&Check for updates automatically", nullptr, true, state.auto_check_updates);
    Separator(help);
    Append(help, MenuCommand::kAbout, L"&About AppLauncher", nullptr, !state.settings_dialog);
    AppendSubMenu(menu, help, L"He&lp");
    Append(menu, MenuCommand::kExit, L"E&xit");
    return static_cast<MenuCommand>(win32ui::TrackContextMenu(menu, screen, owner));
}

MenuCommand TrackResultMenu(HWND owner, POINT screen, bool has_file)
{
    const HMENU menu = CreatePopupMenu();
    Append(menu, MenuCommand::kLaunch, L"&Start", L"Enter");
    Append(menu, MenuCommand::kLaunchElevated, L"Start as &administrator", L"Ctrl+Shift+Enter");
    Append(menu, MenuCommand::kShowFile, L"Show in &folder", L"Ctrl+Enter", has_file);
    return static_cast<MenuCommand>(win32ui::TrackContextMenu(menu, screen, owner));
}

} // namespace app_launcher
