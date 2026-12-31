// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "check.h"
#include "preferences/preferences.h"

#include <win32ui/system/file_io.h>
#include <win32ui/system/paths.h>

namespace app_launcher
{

namespace
{

void TestHotkeys()
{
    Hotkey key;
    CHECK(ParseHotkey(L"Ctrl+Space", &key) && key.modifiers == MOD_CONTROL && key.key == VK_SPACE);
    CHECK(ParseHotkey(L"Win+Shift+K", &key) && key.modifiers == (MOD_WIN | MOD_SHIFT) && key.key == 'K');
    CHECK(ParseHotkey(L" ctrl + Alt + z ", &key) && key.modifiers == (MOD_CONTROL | MOD_ALT) && key.key == 'Z');
    CHECK(ParseHotkey(L"Shift+0", &key) && key.modifiers == MOD_SHIFT && key.key == '0');
    CHECK(ParseHotkey(L"F1", &key) && !key.modifiers && key.key == VK_F1);
    CHECK(ParseHotkey(L"f24", &key) && !key.modifiers && key.key == VK_F24);
    for (const auto* invalid : {L"", L"K", L"Ctrl", L"Ctrl+", L"Alt++K", L"Ctrl+CTRL+K", L"K+Ctrl", L"Win+A+B", L"Bad+Space", L"F0", L"F25", L"Alt+F1x"})
    {
        CHECK(!ParseHotkey(invalid, &key));
    }
}

void CheckDefaults(const Preferences& preferences)
{
    CHECK(preferences.hotkey.modifiers == (MOD_CONTROL | MOD_ALT | MOD_SHIFT));
    CHECK(preferences.hotkey.key == VK_F11);
    CHECK(preferences.theme == win32ui::ThemeMode::kSystem);
    CHECK(!preferences.history && preferences.history_list && preferences.history_count == 3);
    CHECK(preferences.disable_in_fullscreen && !preferences.auto_check_updates);
}

void TestPreferences(const std::wstring& path)
{
    std::wstring error = L"previous error";
    CheckDefaults(LoadPreferences(path, &error));
    CHECK(error.empty());
    std::wstring text;
    CHECK(win32ui::ReadTextFile(path.c_str(), &text, 1024) == ERROR_SUCCESS);
    CHECK(text.find(L"Ctrl+Alt+Shift+F11") != text.npos);
    CHECK(text.find(L"system") != text.npos);
    CheckDefaults(LoadPreferences(path, &error));
    CHECK(error.empty());

    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), LR"({"hotkey":"Win+Shift+\u004b","other":[1,{"x":true},null],"theme":"dark"})") == ERROR_SUCCESS);
    const Preferences dark = LoadPreferences(path, &error);
    CHECK(error.empty());
    CHECK(dark.hotkey.modifiers == (MOD_WIN | MOD_SHIFT));
    CHECK(dark.hotkey.key == 'K');
    CHECK(dark.theme == win32ui::ThemeMode::kDark);

    for (const auto* invalid : {L"", L"[]", L"{} extra", LR"({"theme":"light","hotkey":"K"})", LR"({"theme":"other"})", LR"({"history_count":-1})", LR"({"font_size":73})", LR"({"font_weight":-1})", LR"({"font_face":"01234567890123456789012345678901"})"})
    {
        CHECK(win32ui::WriteTextFileAtomic(path.c_str(), invalid) == ERROR_SUCCESS);
        CheckDefaults(LoadPreferences(path, &error));
        CHECK(!error.empty());
        CHECK(win32ui::ReadTextFile(path.c_str(), &text, 1024) == ERROR_SUCCESS);
        CHECK(text == invalid);
    }

    CHECK(win32ui::WriteFileAtomic(path.c_str(), "{\"theme\":\"\xff\"}") == ERROR_SUCCESS);
    CheckDefaults(LoadPreferences(path, &error));
    CHECK(!error.empty());

    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), LR"({"theme":"custom","theme_preset":"Nord","history":true,"history_count":5})") == ERROR_SUCCESS);
    const Preferences custom = LoadPreferences(path, &error);
    CHECK(error.empty());
    CHECK(custom.hotkey.key == VK_F11);
    CHECK(custom.theme == win32ui::ThemeMode::kCustom);
    CHECK(custom.theme_preset == L"Nord");
    CHECK(custom.history && custom.history_count == 5);
    CHECK(custom.font_face.empty() && custom.font_size == 0 && custom.font_weight == FW_NORMAL && !custom.font_italic);

    const auto light = [](Preferences& preferences) { preferences.theme = win32ui::ThemeMode::kLight; };
    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), LR"({"hotkey":"win+shift+k","disable_in_fullscreen":false,"theme_preset":"Nord","font_face":"Consolas","font_size":14,"font_weight":700,"font_italic":true,"history":true,"history_list":false,"history_count":5,"auto_check_updates":true,"data_next_to_exe":false})") == ERROR_SUCCESS);
    CHECK(ChangePreferences(path, light, &error));
    const Preferences changed = LoadPreferences(path, &error);
    CHECK(error.empty());
    CHECK(changed.theme == win32ui::ThemeMode::kLight);
    CHECK(changed.hotkey.modifiers == (MOD_WIN | MOD_SHIFT) && changed.hotkey.key == 'K' && !changed.disable_in_fullscreen && changed.auto_check_updates);
    CHECK(changed.theme_preset == L"Nord" && changed.history && !changed.history_list && changed.history_count == 5 && !changed.data_next_to_exe);
    CHECK(changed.font_face == L"Consolas" && changed.font_size == 14 && changed.font_weight == FW_BOLD && changed.font_italic);

    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), L"{damaged") == ERROR_SUCCESS);
    CHECK(!ChangePreferences(path, light, &error) && !error.empty());
    CHECK(win32ui::ReadTextFile(path.c_str(), &text, 1024) == ERROR_SUCCESS);
    CHECK(text == L"{damaged");
}

} // namespace

} // namespace app_launcher

int main()
{
    app_launcher::TestHotkeys();
    std::wstring scratch;
    CHECK(win32ui::CreateTempFolder(L"app-launcher-preferences-", &scratch) == ERROR_SUCCESS);
    if (scratch.empty())
    {
        return 1;
    }
    const auto directory = win32ui::JoinPath(scratch, L"data");
    if (SetEnvironmentVariableW(L"APP_LAUNCHER_DATA_DIR", directory.c_str()))
    {
        std::wstring actual;
        std::wstring portable = L"previous";
        CHECK(app_launcher::DataDirectory(&actual, &portable) == ERROR_SUCCESS);
        CHECK(actual == directory && portable.empty());
        CHECK(win32ui::IsDirectory(directory.c_str()));
        CHECK(app_launcher::DataDirectory(&actual, &portable) == ERROR_SUCCESS);
        const auto path = win32ui::JoinPath(directory, L"preferences.json");
        app_launcher::TestPreferences(path);
        CHECK(DeleteFileW(path.c_str()));
        CHECK(RemoveDirectoryW(directory.c_str()));
    }
    else
    {
        CHECK(false);
    }
    CHECK(RemoveDirectoryW(scratch.c_str()));
    return g_failures != 0;
}
