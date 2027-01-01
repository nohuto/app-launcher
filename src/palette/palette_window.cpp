// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "palette/palette_window.h"

#include "catalog/catalog_file.h"
#include "helper/helper_process.h"
#include "helper/shell_launch.h"
#include "match/fuzzy_score.h"
#include "match/launch_history.h"
#include "palette/context_menus.h"
#include "palette/result_row.h"
#include "preferences/preferences.h"

#include <win32ui/gdi/fonts.h>
#include <win32ui/gdi/gdi_cache.h>
#include <win32ui/handle_owner.h>
#include <win32ui/main_window.h>
#include <win32ui/system/date_time.h>
#include <win32ui/system/error_text.h>
#include <win32ui/system/paths.h>
#include <win32ui/system/strings.h>
#include <win32ui/theme/palette.h>
#include <win32ui/theme/theme.h>
#include <win32ui/theme/theme_presets.h>
#include <win32ui/window.h>
#include <win32ui/window_metrics.h>

#include <appmodel.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <ctime>
#include <functional>
#include <string>
#include <vector>

namespace app_launcher
{

namespace
{

#if defined(APP_LAUNCHER_DEV)
constexpr wchar_t kWindowClass[] = L"app-launcher-dev";
#else
constexpr wchar_t kWindowClass[] = L"app-launcher";
#endif
constexpr UINT kShow = WM_APP + 1;
constexpr int kHotkeyId = 1;
constexpr int kQueryId = 100;
constexpr int kResultsId = 101;
constexpr int kVisibleRows = 8;
constexpr int kWidthDip = 640;
constexpr int kMarginDip = 12;
constexpr int kSearchBarDip = 52;
constexpr uint64_t kUpdateCheckInterval = 24 * 60 * 60 * 1000;

enum class Command
{
    kApp,
    kPreferences,
    kStartup,
    kExit,
};

struct Match
{
    CatalogEntry entry;
    Command command;
    int score;
};

struct Palette
{
    LRESULT Handle(UINT message, WPARAM wparam, LPARAM lparam);

    HWND window = nullptr;
    HWND query = nullptr;
    HWND results = nullptr;
    HWND status = nullptr;
    win32ui::FontSet fonts;
    RECT work = {};
    int separator = 0;
    int visible_rows = 0;

    std::wstring data_directory;
    std::wstring portable_directory;
    std::wstring preferences_path;
    std::wstring presets_path;
    std::wstring history_path;
    uint64_t settings_time = 0;
    std::wstring settings_error;
    Hotkey hotkey;
    bool has_hotkey = false;
    HWND fullscreen = nullptr;                                              // has the hotkey for itself
    win32ui::UniqueNative<HWINEVENTHOOK, UnhookWinEvent> foreground_events; // only while disabled in fullscreen
    win32ui::UniqueNative<HWINEVENTHOOK, UnhookWinEvent> fullscreen_events;
    bool auto_check_updates = false;
    uint64_t next_update_check = 0;
    bool startup = false;

    std::wstring catalog_path;
    std::wstring new_path;
    CatalogFile catalog;
    LaunchHistory history;
    bool keeps_history = false;
    bool lists_history = false;
    uint64_t history_count = 0;
    std::vector<Match> matches;
    HelperProcess refresh;
    HelperProcess settings_dialog;
    HelperProcess launch;
    bool awaits_launch = false;
    std::wstring launch_id;
    std::wstring launch_name;
    std::wstring action_error;
};

uint64_t LastWrite(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) ? win32ui::FileTimeTicks(data.ftLastWriteTime) : 0;
}

void OpenDataDirectory(Palette& palette, std::wstring_view directory)
{
    palette.data_directory = directory;
    palette.preferences_path = win32ui::JoinPath(directory, kPreferencesFile);
    palette.presets_path = win32ui::JoinPath(directory, L"theme_presets.rktheme");
    palette.history_path = win32ui::JoinPath(directory, L"history.json");
    palette.catalog_path = win32ui::JoinPath(directory, L"catalog.bin");
    palette.new_path = win32ui::JoinPath(directory, L"catalog.new");
    palette.keeps_history = false;
    palette.history = {};
    palette.refresh = {};
    palette.matches.clear();
    palette.catalog.Open(palette.catalog_path.c_str());
}

uint64_t SettingsTime(const Palette& palette)
{
    return LastWrite(palette.preferences_path) + LastWrite(palette.presets_path);
}

Palette* g_palette = nullptr;

void UpdateHotkey(Palette& palette);

void CALLBACK OnWindowEvent(HWINEVENTHOOK, DWORD, HWND, LONG object, LONG, DWORD, DWORD)
{
    if (object == OBJID_WINDOW)
    {
        UpdateHotkey(*g_palette);
    }
}

void ReadSettings(Palette& palette)
{
    palette.settings_time = SettingsTime(palette);
    const auto settings = LoadPreferences(palette.preferences_path, &palette.settings_error);
    auto preset = settings.theme_preset;
    const auto problem = win32ui::SetThemeMode(settings.theme, palette.presets_path, &preset);
    if (problem.error != win32ui::ThemePresetError::kNone)
    {
        palette.settings_error = L"Check theme_presets.rktheme. " + win32ui::SingleLineText(win32ui::ThemePresetErrorText(problem));
    }
    else if (!win32ui::EqualsInsensitive(preset, settings.theme_preset))
    {
        palette.settings_error = L"There is no theme preset named " + settings.theme_preset + L'.';
    }
    ApplyFont(settings);
    palette.hotkey = settings.hotkey;
    if (settings.disable_in_fullscreen != static_cast<bool>(palette.foreground_events))
    {
        palette.foreground_events.reset(settings.disable_in_fullscreen ? SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnWindowEvent, 0, 0, WINEVENT_OUTOFCONTEXT) : nullptr);
    }
    palette.auto_check_updates = settings.auto_check_updates;
    palette.lists_history = settings.history_list;
    palette.history_count = settings.history_count;
    if (settings.history != palette.keeps_history)
    {
        palette.keeps_history = settings.history;
        palette.history = {};
        if (settings.history)
        {
            palette.history.Load(palette.history_path);
        }
    }
}

bool IsFullscreen(HWND window, DWORD process)
{
    DWORD shell = 0;
    GetWindowThreadProcessId(GetShellWindow(), &shell);
    if (process == shell || win32ui::ClassIs(window, L"Windows.UI.Core.CoreWindow") || GetPropW(window, L"NonRudeHWND"))
    {
        return false;
    }
    MONITORINFO display = {sizeof(display)};
    RECT area = {};
    RECT both = {};
    return !(GetWindowLongW(window, GWL_STYLE) & (WS_DLGFRAME | WS_THICKFRAME)) && GetWindowRect(window, &area) &&
           GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &display) && UnionRect(&both, &area, &display.rcMonitor) && EqualRect(&both, &area);
}

void UpdateHotkey(Palette& palette)
{
    const HWND front = GetForegroundWindow();
    DWORD process = 0;
    const DWORD thread = GetWindowThreadProcessId(front, &process);
    const HWND fullscreen = palette.foreground_events && IsFullscreen(front, process) ? front : nullptr;
    if (fullscreen != palette.fullscreen)
    {
        // it can leave fullscreen and stay in front, also before these events start
        palette.fullscreen = fullscreen;
        palette.fullscreen_events.reset(fullscreen ? SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, OnWindowEvent, process, thread, WINEVENT_OUTOFCONTEXT) : nullptr);
        UpdateHotkey(palette);
    }
    else if (fullscreen && palette.has_hotkey)
    {
        UnregisterHotKey(palette.window, kHotkeyId);
        palette.has_hotkey = false;
    }
    else if (!fullscreen && !palette.has_hotkey)
    {
        palette.has_hotkey = RegisterHotKey(palette.window, kHotkeyId, palette.hotkey.modifiers | MOD_NOREPEAT, palette.hotkey.key) != FALSE;
        if (!palette.has_hotkey && palette.settings_error.empty())
        {
            palette.settings_error = GetLastError() == ERROR_HOTKEY_ALREADY_REGISTERED ? L"The hotkey is already in use." : L"The hotkey is unavailable.";
        }
    }
}

void ApplyFonts(Palette& palette, UINT dpi)
{
    palette.fonts.Create(dpi);
    for (const HWND child : {palette.query, palette.results, palette.status})
    {
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(palette.fonts.ui()), FALSE);
    }
    SendMessageW(palette.results, LB_SETITEMHEIGHT, 0, ResultRowHeight(dpi, palette.fonts.line_height()));
}

void ApplyTheme(Palette& palette)
{
    const BOOL dark = win32ui::ThemeDark();
    DwmSetWindowAttribute(palette.window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const COLORREF border = win32ui::CurrentThemeColors().border;
    DwmSetWindowAttribute(palette.window, DWMWA_BORDER_COLOR, &border, sizeof(border));
    win32ui::ApplyThemeToWindow(palette.results);
    RedrawWindow(palette.window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

RECT WorkArea(HMONITOR display)
{
    MONITORINFO monitor = {sizeof(monitor)};
    GetMonitorInfoW(display, &monitor);
    return monitor.rcWork;
}

int Selection(const Palette& palette)
{
    return static_cast<int>(SendMessageW(palette.results, LB_GETCURSEL, 0, 0));
}

void ReloadSettings(Palette& palette)
{
    ReadSettings(palette);
    UnregisterHotKey(palette.window, kHotkeyId);
    palette.has_hotkey = false;
    UpdateHotkey(palette);
    ApplyFonts(palette, palette.fonts.dpi());
    ApplyTheme(palette);
}

void Layout(Palette& palette, int selected)
{
    const RECT& work = palette.work;
    const UINT dpi = palette.fonts.dpi();
    const int margin = win32ui::Scale(kMarginDip, dpi);
    const int width = std::min<int>(win32ui::Scale(kWidthDip, dpi), work.right - work.left);
    const int line = palette.fonts.line_height();
    const int row = ResultRowHeight(dpi, line);
    const int available = work.bottom - work.top;
    const auto& error = palette.action_error.empty() ? palette.settings_error : palette.action_error;
    const int status = error.empty() ? 0 : line + margin;
    const int bar = std::max(win32ui::Scale(kSearchBarDip, dpi), line + 2 * margin);
    const int content = bar + win32ui::Scale(6, dpi);
    const int list = content + status;
    const int capacity = std::clamp((available - list - margin) / row, 0, kVisibleRows);
    palette.visible_rows = std::min(capacity, static_cast<int>(palette.matches.size()));
    const int results = palette.visible_rows * row;
    const int height = results ? list + results + margin : status ? list
                                                                  : bar;

    // from the full height, so the search box stays in place while the list changes
    const int top = work.top + std::max(0, available - content - margin - kVisibleRows * row) / 3;
    palette.separator = height > bar ? bar - 1 : height;
    MoveWindow(palette.query, 2 * margin, (bar - line) / 2, width - 4 * margin, line, FALSE);
    MoveWindow(palette.status, 2 * margin, content, width - 4 * margin, status, FALSE);
    win32ui::SetTextIfChanged(palette.status, error.c_str());
    MoveWindow(palette.results, margin, list, width - 2 * margin, results, FALSE);
    SetWindowPos(palette.window, nullptr, work.left + (work.right - work.left - width) / 2, top, width, height, SWP_NOACTIVATE | SWP_NOZORDER);
    if (selected != LB_ERR)
    {
        SendMessageW(palette.results, LB_SETCURSEL, selected, 0);
    }
    RedrawWindow(palette.window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

bool Better(const Match& left, const Match& right)
{
    if (left.score != right.score)
    {
        return left.score > right.score;
    }
    if ((left.command == Command::kApp) != (right.command == Command::kApp))
    {
        return left.command == Command::kApp;
    }
    const int name = win32ui::CompareInsensitive(left.entry.name, right.entry.name);
    return name ? name < 0 : left.entry.id < right.entry.id;
}

void FindMatches(Palette& palette)
{
    auto& matches = palette.matches;
    matches.clear();
    const auto query = FoldQuery(win32ui::WindowText(palette.query));
    const auto now = static_cast<uint64_t>(std::time(nullptr));
    const auto add = [&](CatalogEntry entry, Command command) {
        // time 0, so launches too old to count are still listed
        if (query.empty() && (!palette.lists_history || !palette.history.Weight(entry.id, 0)))
        {
            return;
        }
        const int score = AppScore(query, entry.name, entry.id);
        if (score == kNoMatch)
        {
            return;
        }
        const int weight = command == Command::kApp ? palette.history.Weight(entry.id, now) : 0;
        if (command == Command::kStartup)
        {
            entry.name = palette.startup ? L"Start with Windows is on" : L"Start with Windows is off";
        }
        matches.push_back({entry, command, score + weight});
    };
    for (const auto& app : palette.catalog.entries())
    {
        add(app, Command::kApp);
    }
    if (!query.empty())
    {
        add({{}, L"Preferences", {}}, Command::kPreferences);
        add({{}, L"Start with Windows", {}}, Command::kStartup);
        add({{}, L"Exit", {}}, Command::kExit);
    }
    std::ranges::sort(matches, Better);
    if (query.empty() && matches.size() > palette.history_count)
    {
        matches.resize(static_cast<size_t>(palette.history_count));
    }
}

void Rebuild(Palette& palette, std::wstring_view selected_id = {}, Command command = Command::kApp)
{
    const win32ui::RedrawScope redraw(palette.results, RDW_INVALIDATE | RDW_NOERASE);
    SendMessageW(palette.results, LB_RESETCONTENT, 0, 0);
    FindMatches(palette);
    size_t text_bytes = 0;
    for (const auto& match : palette.matches)
    {
        text_bytes += (match.entry.name.size() + 1) * sizeof(wchar_t);
    }
    // without it the list box grows in small steps, which fragments the heap with thousands of apps
    SendMessageW(palette.results, LB_INITSTORAGE, palette.matches.size(), static_cast<LPARAM>(text_bytes));
    int selected = palette.matches.empty() ? LB_ERR : 0;
    for (const auto& match : palette.matches)
    {
        const auto index = SendMessageW(palette.results, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(match.entry.name.data()));
        if (match.command == command && match.entry.id == selected_id)
        {
            selected = static_cast<int>(index);
        }
    }
    const int rows = std::min(kVisibleRows, static_cast<int>(palette.matches.size()));
    if (rows != palette.visible_rows || !IsWindowVisible(palette.window) || command == Command::kStartup)
    {
        Layout(palette, selected);
    }
    else if (selected != LB_ERR)
    {
        SendMessageW(palette.results, LB_SETCURSEL, selected, 0);
    }
}

void ShowError(Palette& palette, std::wstring_view what, DWORD error)
{
    palette.action_error = win32ui::SingleLineText(std::wstring(what) + L"  " + win32ui::FormatWin32Error(error));
    if (IsWindowVisible(palette.window))
    {
        Layout(palette, Selection(palette));
    }
}

void Refresh(Palette& palette)
{
    if (palette.refresh.handle())
    {
        return;
    }
    FILETIME now = {};
    GetSystemTimeAsFileTime(&now);
    // unsigned, so a file time in the future counts as too old
    constexpr uint64_t kDay = 24ULL * 60 * 60 * 10'000'000;
    const auto pixels = static_cast<uint32_t>(ResultIconPixels(palette.fonts.dpi()));
    const auto side = std::to_wstring(pixels);
    if (pixels != palette.catalog.icon_pixels() || win32ui::FileTimeTicks(now) - LastWrite(palette.catalog_path) > kDay)
    {
        palette.refresh.Start({kRefreshCatalog, side, palette.new_path});
    }
    else
    {
        palette.refresh.Start({kRefreshCatalog, side, palette.new_path, palette.catalog_path});
    }
}

void FinishRefresh(Palette& palette)
{
    CatalogFile candidate;
    DWORD error = palette.refresh.TakeResult();
    if (!error)
    {
        error = candidate.Open(palette.new_path.c_str());
    }
    // while another program has the file open the old catalog has to stay
    if (CatalogFile current; !error && palette.catalog.icon_pixels() && current.Open(palette.catalog_path.c_str()) == ERROR_SHARING_VIOLATION)
    {
        return;
    }
    if (!error)
    {
        std::wstring id;
        Command command = Command::kApp;
        // before the first list only commands are there, so that selection doesnt count
        if (const int index = Selection(palette); index != LB_ERR && palette.catalog.icon_pixels())
        {
            id = palette.matches[index].entry.id;
            command = palette.matches[index].command;
        }
        // a mapped file cant be replaced
        palette.matches.clear();
        palette.catalog.Close();
        candidate.Close();
        // MoveFileTo would block typing with its retries, the next refresh tries again
        MoveFileExW(win32ui::ExtendedPath(palette.new_path.c_str()).c_str(), win32ui::ExtendedPath(palette.catalog_path.c_str()).c_str(), MOVEFILE_REPLACE_EXISTING);
        error = palette.catalog.Open(palette.catalog_path.c_str());
        Rebuild(palette, id, command);
    }
    // no message while an older catalog still works
    if (error && !palette.catalog.icon_pixels() && IsWindowVisible(palette.window))
    {
        ShowError(palette, L"Could not list the installed apps.", error);
    }
}

void Hide(Palette& palette)
{
    palette.action_error.clear();
    palette.awaits_launch = false;
    EndMenu();
    ShowWindow(palette.window, SW_HIDE);
    // with no other window to activate the edit would keep the focus and its blinking caret
    SetFocus(nullptr);
    // a window that Windows didnt let come to the front keeps flashing while hidden
    FLASHWINFO flash = {sizeof(flash), palette.window, FLASHW_STOP};
    FlashWindowEx(&flash);
}

void Show(Palette& palette)
{
    if (IsWindowVisible(palette.window))
    {
        return;
    }
    // a locked file or a taken hotkey can be free again
    if (!palette.settings_error.empty() || SettingsTime(palette) != palette.settings_time)
    {
        ReloadSettings(palette);
    }
    palette.startup = StartsWithWindows();
    POINT cursor = {};
    GetCursorPos(&cursor);
    const HMONITOR display = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    palette.work = WorkArea(display);
    if (MonitorFromWindow(palette.window, MONITOR_DEFAULTTONEAREST) != display)
    {
        // another display can change the DPI, which Rebuild needs
        SetWindowPos(palette.window, nullptr, palette.work.left, palette.work.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    Rebuild(palette);
    ShowWindow(palette.window, SW_SHOW);
    SetForegroundWindow(palette.window);
    SetFocus(palette.query);
    SendMessageW(palette.query, EM_SETSEL, 0, -1);
    UpdateWindow(palette.window);
    Refresh(palette);
}

void FinishLaunch(Palette& palette, DWORD error)
{
    if (error == ERROR_SUCCESS)
    {
        if (palette.awaits_launch)
        {
            Hide(palette);
        }
        if (palette.keeps_history && !palette.launch_id.empty())
        {
            palette.history.Record(palette.launch_id, static_cast<uint64_t>(std::time(nullptr)));
        }
        if (palette.auto_check_updates && !palette.launch_id.empty() && !IsWindowVisible(palette.window) && !palette.settings_dialog.handle() && GetTickCount64() >= palette.next_update_check &&
            !palette.settings_dialog.Start({kCheckUpdatesSilent, palette.preferences_path, palette.presets_path}))
        {
            palette.next_update_check = GetTickCount64() + kUpdateCheckInterval;
        }
    }
    else if (error != ERROR_CANCELLED)
    {
        ShowError(palette, palette.launch_name, error);
    }
}

void Launch(Palette& palette, std::wstring_view name, std::wstring_view verb, std::wstring_view target)
{
    // a window opened again can launch while an earlier helper hangs
    if (palette.launch.handle() && palette.awaits_launch)
    {
        return;
    }
    palette.launch_name = name;
    palette.launch_id = verb == kLaunchApp || verb == kLaunchElevated ? target : std::wstring_view{};
    const DWORD error = palette.launch.Start({verb, target});
    palette.awaits_launch = !error;
    if (error)
    {
        FinishLaunch(palette, error);
    }
}

void ToggleStartup(Palette& palette)
{
    if (const DWORD error = SetStartWithWindows(!palette.startup))
    {
        ShowError(palette, L"Start with Windows", error);
        return;
    }
    palette.startup = !palette.startup;
    palette.action_error.clear();
    Rebuild(palette, {}, Command::kStartup);
}

void Activate(Palette& palette, std::wstring_view verb)
{
    const int index = Selection(palette);
    if (index == LB_ERR)
    {
        return;
    }
    const auto& match = palette.matches[index];
    switch (match.command)
    {
    case Command::kApp:
        Launch(palette, match.entry.name, verb, match.entry.id);
        break;
    case Command::kPreferences:
        Launch(palette, match.entry.name, kOpenFile, verb == kShowAppFile ? palette.data_directory : palette.preferences_path);
        break;
    case Command::kStartup:
        ToggleStartup(palette);
        break;
    case Command::kExit:
        DestroyWindow(palette.window);
        break;
    }
}

void ChangeSettings(Palette& palette, const std::function<void(Preferences& preferences)>& change)
{
    palette.action_error.clear();
    if (ChangePreferences(palette.preferences_path, change, &palette.action_error))
    {
        ReloadSettings(palette);
    }
    Rebuild(palette);
    Layout(palette, Selection(palette));
}

void ClearHistory(Palette& palette)
{
    if (!DeleteFileW(palette.history_path.c_str()))
    {
        ShowError(palette, L"Clear history", GetLastError());
        return;
    }
    if (palette.keeps_history)
    {
        palette.history.Load(palette.history_path);
    }
    Rebuild(palette);
}

void SwitchDataDirectory(Palette& palette)
{
    const bool next_to_exe = palette.data_directory != palette.portable_directory;
    palette.action_error.clear();
    if (!ChangePreferences(win32ui::JoinPath(palette.portable_directory, kPreferencesFile), [&](Preferences& preferences) { preferences.data_next_to_exe = next_to_exe; }, &palette.action_error))
    {
        Layout(palette, Selection(palette));
        return;
    }
    std::wstring directory;
    if (const DWORD error = DataDirectory(&directory, &palette.portable_directory))
    {
        ShowError(palette, L"Could not open the data folder.", error);
        return;
    }
    OpenDataDirectory(palette, directory);
    ReloadSettings(palette);
    Rebuild(palette);
    Layout(palette, Selection(palette));
    Refresh(palette);
}

void ShowResultMenu(Palette& palette, POINT screen)
{
    POINT point = screen;
    ScreenToClient(palette.results, &point);
    const auto hit = SendMessageW(palette.results, LB_ITEMFROMPOINT, 0, MAKELPARAM(point.x, point.y));
    if (HIWORD(hit) || palette.matches[LOWORD(hit)].command != Command::kApp)
    {
        return;
    }
    SendMessageW(palette.results, LB_SETCURSEL, LOWORD(hit), 0);
    // valid ids of Store apps only fail for the missing buffers
    UINT32 family = 0;
    UINT32 name = 0;
    const bool store = ParseApplicationUserModelId(palette.matches[LOWORD(hit)].entry.id.data(), &family, nullptr, &name, nullptr) == ERROR_INSUFFICIENT_BUFFER;
    switch (TrackResultMenu(palette.window, screen, !store))
    {
    case MenuCommand::kLaunch:
        Activate(palette, kLaunchApp);
        break;
    case MenuCommand::kLaunchElevated:
        Activate(palette, kLaunchElevated);
        break;
    case MenuCommand::kShowFile:
        Activate(palette, kShowAppFile);
        break;
    default:
        break;
    }
}

void OpenDialog(Palette& palette, std::wstring_view verb)
{
    if (const DWORD error = palette.settings_dialog.Start({verb, palette.preferences_path, palette.presets_path}))
    {
        ShowError(palette, L"Could not open the dialog.", error);
    }
}

void ShowSearchMenu(Palette& palette, POINT screen)
{
    const SearchMenuState state{
        .settings_dialog = palette.settings_dialog.handle() != nullptr,
        .keeps_history = palette.keeps_history,
        .lists_history = palette.lists_history,
        .has_history = LastWrite(palette.history_path) != 0,
        .disable_in_fullscreen = static_cast<bool>(palette.foreground_events),
        .startup = palette.startup,
        .portable = !palette.portable_directory.empty(),
        .data_next_to_exe = palette.data_directory == palette.portable_directory,
        .auto_check_updates = palette.auto_check_updates,
    };
    const MenuCommand command = TrackSearchMenu(palette.window, palette.query, screen, state);
    switch (command)
    {
    case MenuCommand::kCut:
        SendMessageW(palette.query, WM_CUT, 0, 0);
        break;
    case MenuCommand::kCopy:
        SendMessageW(palette.query, WM_COPY, 0, 0);
        break;
    case MenuCommand::kPaste:
        SendMessageW(palette.query, WM_PASTE, 0, 0);
        break;
    case MenuCommand::kSelectAll:
        SendMessageW(palette.query, EM_SETSEL, 0, -1);
        break;
    case MenuCommand::kSystemTheme:
    case MenuCommand::kLightTheme:
    case MenuCommand::kDarkTheme:
    case MenuCommand::kCustomTheme:
        ChangeSettings(palette, [&](Preferences& preferences) {
            preferences.theme = static_cast<win32ui::ThemeMode>(static_cast<int>(command) - static_cast<int>(MenuCommand::kSystemTheme));
        });
        break;
    case MenuCommand::kThemePresets:
        OpenDialog(palette, kEditThemes);
        break;
    case MenuCommand::kFont:
        OpenDialog(palette, kChooseFont);
        break;
    case MenuCommand::kKeepHistory:
        ChangeSettings(palette, [&](Preferences& preferences) { preferences.history = !palette.keeps_history; });
        break;
    case MenuCommand::kListHistory:
        ChangeSettings(palette, [&](Preferences& preferences) { preferences.history_list = !palette.lists_history; });
        break;
    case MenuCommand::kClearHistory:
        ClearHistory(palette);
        break;
    case MenuCommand::kDisableInFullscreen:
        ChangeSettings(palette, [&](Preferences& preferences) { preferences.disable_in_fullscreen = !palette.foreground_events; });
        break;
    case MenuCommand::kStartup:
        ToggleStartup(palette);
        break;
    case MenuCommand::kDataNextToExe:
        SwitchDataDirectory(palette);
        break;
    case MenuCommand::kPreferences:
        Launch(palette, L"Preferences", kOpenFile, palette.preferences_path);
        break;
    case MenuCommand::kCheckUpdates:
        OpenDialog(palette, kCheckUpdates);
        break;
    case MenuCommand::kAutoCheckUpdates:
        ChangeSettings(palette, [&](Preferences& preferences) { preferences.auto_check_updates = !palette.auto_check_updates; });
        break;
    case MenuCommand::kAbout:
        OpenDialog(palette, kAbout);
        break;
    case MenuCommand::kExit:
        DestroyWindow(palette.window);
        break;
    default:
        break;
    }
}

// the edit would show its own menu instead of asking its parent
LRESULT CALLBACK QueryProc(HWND query, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR)
{
    return message == WM_CONTEXTMENU ? SendMessageW(GetParent(query), message, wparam, lparam) : DefSubclassProc(query, message, wparam, lparam);
}

void DeleteWord(HWND edit)
{
    DWORD first = 0;
    DWORD last = 0;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
    if (first == last)
    {
        // Ctrl is still down, so this moves by a word
        SendMessageW(edit, WM_KEYDOWN, VK_LEFT, 1);
        SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&first), 0);
        SendMessageW(edit, EM_SETSEL, first, last);
    }
    SendMessageW(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
}

bool HandleInput(Palette& palette, const MSG& message)
{
    if (message.hwnd == palette.results && message.message == WM_LBUTTONDBLCLK)
    {
        return true;
    }
    if (message.hwnd == palette.results && message.message == WM_LBUTTONDOWN)
    {
        const auto hit = SendMessageW(palette.results, LB_ITEMFROMPOINT, 0, message.lParam);
        if (!HIWORD(hit))
        {
            SendMessageW(palette.results, LB_SETCURSEL, LOWORD(hit), 0);
            Activate(palette, kLaunchApp);
        }
        return true;
    }
    if (message.hwnd != palette.query || message.message != WM_KEYDOWN)
    {
        return false;
    }
    const bool control = GetKeyState(VK_CONTROL) < 0;
    int step = 0;
    switch (message.wParam)
    {
    case VK_UP:
        step = -1;
        break;
    case VK_DOWN:
        step = 1;
        break;
    case VK_PRIOR:
        step = -palette.visible_rows;
        break;
    case VK_NEXT:
        step = palette.visible_rows;
        break;
    case VK_RETURN:
        if (!(HIWORD(message.lParam) & KF_REPEAT))
        {
            Activate(palette, !control ? kLaunchApp : GetKeyState(VK_SHIFT) < 0 ? kLaunchElevated
                                                                                : kShowAppFile);
        }
        return true;
    case VK_ESCAPE:
        Hide(palette);
        return true;
    case VK_BACK:
        if (control)
        {
            DeleteWord(palette.query);
        }
        return control;
    default:
        return false;
    }
    if (!palette.matches.empty())
    {
        const int index = std::clamp(Selection(palette) + step, 0, static_cast<int>(palette.matches.size()) - 1);
        SendMessageW(palette.results, LB_SETCURSEL, index, 0);
    }
    return true;
}

bool CreateControls(Palette& palette, HINSTANCE instance)
{
    // names the next control for screen readers, SetAccessibleName would load COM
    const auto label = [&](const wchar_t* text) {
        CreateWindowExW(0, WC_STATICW, text, WS_CHILD, 0, 0, 0, 0, palette.window, nullptr, instance, nullptr);
    };
    label(L"Search apps");
    palette.query = CreateWindowExW(0, WC_EDITW, nullptr, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, palette.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kQueryId)), instance, nullptr);
    label(L"Results");
    palette.results = CreateWindowExW(0, WC_LISTBOXW, nullptr, WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT, 0, 0, 0, 0, palette.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kResultsId)), instance, nullptr);
    palette.status = CreateWindowExW(0, WC_STATICW, nullptr, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS, 0, 0, 0, 0, palette.window, nullptr, instance, nullptr);
    return palette.query && palette.results && palette.status && SetWindowSubclass(palette.query, QueryProc, 0, 0);
}

LRESULT Palette::Handle(UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_CREATE:
        if (!CreateControls(*this, reinterpret_cast<const CREATESTRUCTW*>(lparam)->hInstance))
        {
            return -1;
        }
        ApplyFonts(*this, win32ui::WindowDpi(window));
        ApplyTheme(*this);
        return 0;
    case WM_HOTKEY:
        if (wparam == kHotkeyId)
        {
            if (IsWindowVisible(window))
            {
                Hide(*this);
            }
            else
            {
                // the window in front can have gone fullscreen since it got there
                UpdateHotkey(*this);
                if (!fullscreen)
                {
                    Show(*this);
                }
            }
        }
        return 0;
    case kShow:
        Show(*this);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == kQueryId && HIWORD(wparam) == EN_CHANGE)
        {
            Rebuild(*this);
        }
        return 0;
    case WM_DRAWITEM:
        {
            const auto& draw = *reinterpret_cast<const DRAWITEMSTRUCT*>(lparam);
            if (draw.itemID < matches.size())
            {
                const auto& app = matches[draw.itemID].entry;
                DrawResultRow(draw.hDC, draw.rcItem, {app.name, app.icon, catalog.icon_pixels()}, fonts.ui(), fonts.dpi(), (draw.itemState & ODS_SELECTED) != 0);
            }
            return TRUE;
        }
    case WM_CONTEXTMENU:
        {
            POINT screen = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            if (reinterpret_cast<HWND>(wparam) == results)
            {
                ShowResultMenu(*this, screen);
                return 0;
            }
            if (lparam == -1)
            {
                RECT rect = {};
                GetWindowRect(query, &rect);
                screen = {rect.left, rect.bottom};
            }
            ShowSearchMenu(*this, screen);
            return 0;
        }
    case WM_SETFOCUS:
        SetFocus(query);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wparam) == WA_INACTIVE)
        {
            Hide(*this);
        }
        return 0;
    case WM_DPICHANGED:
        work = WorkArea(MonitorFromRect(reinterpret_cast<const RECT*>(lparam), MONITOR_DEFAULTTONEAREST));
        ApplyFonts(*this, HIWORD(wparam));
        Layout(*this, Selection(*this));
        return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
        {
            const HDC dc = reinterpret_cast<HDC>(wparam);
            const auto& colors = win32ui::CurrentThemeColors();
            SetTextColor(dc, message == WM_CTLCOLORSTATIC ? colors.error : colors.text);
            SetBkColor(dc, colors.background);
            return reinterpret_cast<LRESULT>(win32ui::ThemeBrush(win32ui::ThemeFill::kBackground));
        }
    case WM_ERASEBKGND:
        {
            const HDC dc = reinterpret_cast<HDC>(wparam);
            RECT client = {};
            GetClientRect(window, &client);
            FillRect(dc, &client, win32ui::ThemeBrush(win32ui::ThemeFill::kBackground));
            const RECT line = {0, separator, client.right, separator + 1};
            FillRect(dc, &line, win32ui::CachedBrush(win32ui::CurrentThemeColors().border));
            return TRUE;
        }
    case WM_SYSCOMMAND:
        // Alt+F4 hides, WM_CLOSE from the installer has to end the process
        if ((wparam & 0xFFF0) == SC_CLOSE)
        {
            Hide(*this);
            return 0;
        }
        break;
    case WM_DISPLAYCHANGE:
        UpdateHotkey(*this);
        break;
    case WM_SETTINGCHANGE:
        if (wparam == SPI_SETNONCLIENTMETRICS)
        {
            ApplyFonts(*this, fonts.dpi());
            Layout(*this, Selection(*this));
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    if (win32ui::ThemeMessage(message, lparam))
    {
        ApplyTheme(*this);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

int RunPalette(HINSTANCE instance)
{
    const win32ui::UniqueHandle single(CreateMutexW(nullptr, TRUE, kWindowClass));
    // an instance running as administrator denies access
    if (!single || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        // owned by the first one until its window exists
        WaitForSingleObject(single.get(), 5000);
        if (const HWND running = FindWindowW(kWindowClass, nullptr))
        {
            DWORD process_id = 0;
            GetWindowThreadProcessId(running, &process_id);
            AllowSetForegroundWindow(process_id);
            return PostMessageW(running, kShow, 0, 0) ? 0 : static_cast<int>(GetLastError());
        }
        return 0;
    }

    Palette palette;
    std::wstring directory;
    if (const DWORD error = DataDirectory(&directory, &palette.portable_directory))
    {
        return static_cast<int>(error);
    }
    OpenDataDirectory(palette, directory);
    g_palette = &palette;
    ReadSettings(palette);

    // no class icon, nothing shows it and loading it brings in the image codecs
    if (win32ui::RegisterWindowClass(instance, kWindowClass, &win32ui::ObjectWindowProc<Palette, &Palette::window, &Palette::Handle>, 0, CS_DROPSHADOW) != ERROR_SUCCESS ||
        !CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_COMPOSITED, kWindowClass, L"AppLauncher", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 0, 0, nullptr, nullptr, instance, &palette))
    {
        return static_cast<int>(GetLastError());
    }
    ReleaseMutex(single.get());
    const DWORD corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(palette.window, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));

    UpdateHotkey(palette);
    if (!palette.settings_error.empty())
    {
        Show(palette);
    }

    for (;;)
    {
        HANDLE handles[3] = {};
        DWORD count = 0;
        for (const HANDLE process : {palette.launch.handle(), palette.refresh.handle(), palette.settings_dialog.handle()})
        {
            if (process)
            {
                handles[count++] = process;
            }
        }
        const DWORD ready = MsgWaitForMultipleObjectsEx(count, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (ready == WAIT_FAILED)
        {
            return static_cast<int>(GetLastError());
        }
        if (ready - WAIT_OBJECT_0 < count)
        {
            const HANDLE ended = handles[ready - WAIT_OBJECT_0];
            if (ended == palette.launch.handle())
            {
                FinishLaunch(palette, palette.launch.TakeResult());
            }
            else if (ended == palette.refresh.handle())
            {
                FinishRefresh(palette);
            }
            else if (const DWORD error = palette.settings_dialog.TakeResult())
            {
                ShowError(palette, L"Could not open the dialog.", error);
            }
        }

        MSG message = {};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                return static_cast<int>(message.wParam);
            }
            if (!HandleInput(palette, message))
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }
}

} // namespace app_launcher
