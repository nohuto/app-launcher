// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "preferences/preferences.h"

#include <win32ui/gdi/fonts.h>
#include <win32ui/json/reader.h>
#include <win32ui/json/writer.h>
#include <win32ui/system/error_text.h>
#include <win32ui/system/file_io.h>
#include <win32ui/system/paths.h>
#include <win32ui/system/registry_value.h>
#include <win32ui/system/strings.h>
#include <win32ui/system/update_checker.h>

#include <utility>

namespace app_launcher
{

namespace
{

#if defined(APP_LAUNCHER_DEV)
constexpr wchar_t kName[] = L"app-launcher-dev";
constexpr wchar_t kDataFolder[] = L"Noverse\\AppLauncherDev";
constexpr wchar_t kDefaultHotkey[] = L"Ctrl+Alt+Shift+F11";
#else
constexpr wchar_t kName[] = L"app-launcher";
constexpr wchar_t kDataFolder[] = L"Noverse\\AppLauncher";
constexpr wchar_t kDefaultHotkey[] = L"Ctrl+Space";
#endif
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kApprovedKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

std::wstring EnvironmentVariable(const wchar_t* name)
{
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    std::wstring value(size, L'\0');
    if (size)
    {
        value.resize(GetEnvironmentVariableW(name, value.data(), size));
    }
    return value;
}

std::wstring StartupCommand()
{
    return L"\"" + win32ui::ModulePath() + L"\"";
}

bool SavePreferences(const std::wstring& path, const Preferences& preferences, std::wstring* error)
{
    win32ui::JsonWriter writer;
    writer.BeginObject();
    writer.String(L"hotkey", preferences.hotkey_text);
    writer.Bool(L"disable_in_fullscreen", preferences.disable_in_fullscreen);
    writer.String(L"theme", win32ui::ThemeModeName(preferences.theme));
    writer.String(L"theme_preset", preferences.theme_preset);
    writer.String(L"font_face", preferences.font_face);
    writer.Unsigned(L"font_size", preferences.font_size);
    writer.Unsigned(L"font_weight", preferences.font_weight);
    writer.Bool(L"font_italic", preferences.font_italic);
    writer.Bool(L"history", preferences.history);
    writer.Bool(L"history_list", preferences.history_list);
    writer.Unsigned(L"history_count", preferences.history_count);
    writer.Bool(L"auto_check_updates", preferences.auto_check_updates);
    writer.Bool(L"data_next_to_exe", preferences.data_next_to_exe);
    writer.End();
    if (const DWORD failure = win32ui::WriteTextFileAtomic(path.c_str(), writer.Take()))
    {
        *error = L"Could not write preferences.json. " + win32ui::SingleLineText(win32ui::FormatWin32Error(failure));
        return false;
    }
    return true;
}

} // namespace

DWORD DataDirectory(std::wstring* path, std::wstring* portable)
{
    portable->clear();
#if defined(APP_LAUNCHER_DEV)
    *path = EnvironmentVariable(L"APP_LAUNCHER_DATA_DIR");
    if (!path->empty())
    {
        *path = win32ui::FullPath(path->c_str());
        return win32ui::EnsureDirectory(path->c_str());
    }
#endif
    auto next_to_exe = win32ui::PortableDataDirectory(kUninstallKey);
    if (!next_to_exe.empty() && win32ui::IsWritableDirectory(next_to_exe.c_str()))
    {
        *portable = std::move(next_to_exe);
        std::wstring error;
        if (LoadPreferences(win32ui::JoinPath(*portable, kPreferencesFile), &error).data_next_to_exe)
        {
            *path = *portable;
            return ERROR_SUCCESS;
        }
    }
    // SHGetKnownFolderPath would load shell32
    const std::wstring local = EnvironmentVariable(L"LOCALAPPDATA");
    if (local.empty())
    {
        return ERROR_ENVVAR_NOT_FOUND;
    }
    *path = win32ui::JoinPath(local, kDataFolder);
    return win32ui::EnsureDirectory(path->c_str());
}

bool ParseHotkey(std::wstring_view text, Hotkey* hotkey)
{
    UINT modifiers = 0;
    for (size_t plus = text.find(L'+'); plus != text.npos; plus = text.find(L'+'))
    {
        const auto part = win32ui::TrimView(text.substr(0, plus));
        const UINT flag = win32ui::EqualsInsensitive(part, L"Ctrl")    ? MOD_CONTROL
                          : win32ui::EqualsInsensitive(part, L"Alt")   ? MOD_ALT
                          : win32ui::EqualsInsensitive(part, L"Shift") ? MOD_SHIFT
                          : win32ui::EqualsInsensitive(part, L"Win")   ? MOD_WIN
                                                                       : 0;
        if (!flag || (modifiers & flag))
        {
            return false;
        }
        modifiers |= flag;
        text.remove_prefix(plus + 1);
    }

    text = win32ui::TrimView(text);
    UINT key = 0;
    if (text.size() > 1 && win32ui::StartsWithInsensitive(text, L"F"))
    {
        const auto number = win32ui::ParseUnsigned(text.substr(1));
        if (text[1] < L'1' || text[1] > L'9' || !number || *number > 24)
        {
            return false;
        }
        key = VK_F1 + static_cast<UINT>(*number) - 1;
    }
    else if (win32ui::EqualsInsensitive(text, L"Space"))
    {
        key = VK_SPACE;
    }
    else if (text.size() == 1 && text[0] >= L'a' && text[0] <= L'z')
    {
        key = text[0] - L'a' + L'A';
    }
    else if (text.size() == 1 && ((text[0] >= L'A' && text[0] <= L'Z') || (text[0] >= L'0' && text[0] <= L'9')))
    {
        key = text[0];
    }
    else
    {
        return false;
    }
    if (!modifiers && (key < VK_F1 || key > VK_F24))
    {
        return false;
    }
    *hotkey = {modifiers, key};
    return true;
}

Preferences LoadPreferences(const std::wstring& path, std::wstring* error)
{
    error->clear();
    Preferences defaults;
    defaults.hotkey_text = kDefaultHotkey;
    ParseHotkey(kDefaultHotkey, &defaults.hotkey);
    defaults.theme_preset = L"Default Dark";
    std::wstring text;
    const DWORD status = win32ui::ReadTextFile(path.c_str(), &text, 64 * 1024, false);
    if (status == ERROR_FILE_NOT_FOUND)
    {
        SavePreferences(path, defaults, error);
        return defaults;
    }
    if (status)
    {
        *error = L"Could not read preferences.json. " + win32ui::SingleLineText(win32ui::FormatWin32Error(status));
        return defaults;
    }

    Preferences preferences = defaults;
    win32ui::JsonReader reader(text, error);
    const bool valid = reader.Object([&](const std::wstring& key) {
        if (key == L"disable_in_fullscreen")
        {
            return reader.Bool(&preferences.disable_in_fullscreen);
        }
        if (key == L"theme_preset")
        {
            return reader.String(&preferences.theme_preset);
        }
        if (key == L"font_face")
        {
            return reader.String(&preferences.font_face) && (preferences.font_face.size() < LF_FACESIZE || reader.Fail(L"Invalid font."));
        }
        if (key == L"font_size" || key == L"font_weight")
        {
            const bool size = key == L"font_size";
            uint64_t value = 0;
            if (!reader.Unsigned(&value) || value > (size ? kMaxFontSize : FW_BLACK))
            {
                return reader.Fail(size ? L"Invalid font size." : L"Invalid font weight.");
            }
            (size ? preferences.font_size : preferences.font_weight) = static_cast<int>(value);
            return true;
        }
        if (key == L"font_italic")
        {
            return reader.Bool(&preferences.font_italic);
        }
        if (key == L"history")
        {
            return reader.Bool(&preferences.history);
        }
        if (key == L"history_list")
        {
            return reader.Bool(&preferences.history_list);
        }
        if (key == L"history_count")
        {
            return reader.Unsigned(&preferences.history_count);
        }
        if (key == L"auto_check_updates")
        {
            return reader.Bool(&preferences.auto_check_updates);
        }
        if (key == L"data_next_to_exe")
        {
            return reader.Bool(&preferences.data_next_to_exe);
        }
        if (key != L"theme" && key != L"hotkey")
        {
            return reader.Skip();
        }
        std::wstring value;
        if (!reader.String(&value))
        {
            return false;
        }
        if (key == L"hotkey")
        {
            preferences.hotkey_text = value;
            return ParseHotkey(value, &preferences.hotkey) || reader.Fail(L"Invalid hotkey.");
        }
        return win32ui::ParseThemeMode(value, &preferences.theme) || reader.Fail(L"Invalid theme.");
    });
    if (!valid || !reader.End())
    {
        error->insert(0, L"Check preferences.json. ");
        return defaults;
    }
    return preferences;
}

bool ChangePreferences(const std::wstring& path, const std::function<void(Preferences& preferences)>& change, std::wstring* error)
{
    auto preferences = LoadPreferences(path, error);
    if (!error->empty())
    {
        return false;
    }
    change(preferences);
    return SavePreferences(path, preferences, error);
}

LOGFONTW PreferredFont(const Preferences& preferences)
{
    LOGFONTW font = win32ui::MessageFontLogFont(0);
    if (!preferences.font_face.empty())
    {
        font.lfFaceName[preferences.font_face.copy(font.lfFaceName, LF_FACESIZE - 1)] = L'\0';
        font.lfCharSet = DEFAULT_CHARSET;
    }
    if (preferences.font_size)
    {
        font.lfHeight = win32ui::FontHeight(preferences.font_size);
    }
    font.lfWeight = preferences.font_weight;
    font.lfItalic = preferences.font_italic;
    return font;
}

void ApplyFont(const Preferences& preferences)
{
    const LOGFONTW font = PreferredFont(preferences);
    // without a custom one the font follows changes in Windows
    const bool custom = !preferences.font_face.empty() || preferences.font_size || preferences.font_weight != FW_NORMAL || preferences.font_italic;
    win32ui::SetCustomFont(custom ? &font : nullptr);
}

bool StartsWithWindows()
{
    // Task Manager keeps the entry and marks it as disabled here with an odd first byte
    BYTE state[12] = {};
    DWORD size = sizeof(state);
    RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kName, RRF_RT_REG_BINARY, nullptr, state, &size);
    std::wstring command;
    return !(state[0] & 1) && win32ui::ReadRegistryString(HKEY_CURRENT_USER, kRunKey, kName, &command) == ERROR_SUCCESS && win32ui::EqualsInsensitive(command, StartupCommand());
}

DWORD SetStartWithWindows(bool enabled)
{
    if (!enabled)
    {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kName);
        return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : static_cast<DWORD>(status);
    }
    const std::wstring command = StartupCommand();
    // limit of the Run key
    if (command.size() > MAX_PATH)
    {
        return ERROR_FILENAME_EXCED_RANGE;
    }
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kName);
    return win32ui::WriteRegistryString(HKEY_CURRENT_USER, kRunKey, kName, command.c_str());
}

} // namespace app_launcher
