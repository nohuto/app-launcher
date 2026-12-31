// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "preferences/settings_dialog.h"

#include "helper/shell_launch.h"
#include "helper/update_check.h"
#include "preferences/preferences.h"

#include <win32ui/dialog/dialog_window.h>
#include <win32ui/dialog/font_picker.h>
#include <win32ui/dialog/message_dialog.h>
#include <win32ui/gdi/fonts.h>
#include <win32ui/main_window.h>
#include <win32ui/system/app_runtime.h>
#include <win32ui/theme/preset_editor.h>
#include <win32ui/theme/theme_presets.h>

#include <commctrl.h>

#include <algorithm>

namespace app_launcher
{

DWORD ShowDialog(std::wstring_view verb, const std::wstring& preferences_path, const std::wstring& presets_path)
{
    const win32ui::GuiRuntime runtime;
    if (!win32ui::RegisterDialogClass(GetModuleHandleW(nullptr), L"app-launcher.Dialog", false, 1))
    {
        return GetLastError();
    }
    std::wstring error;
    auto preferences = LoadPreferences(preferences_path, &error);
    win32ui::SetThemeMode(preferences.theme, presets_path, &preferences.theme_preset);
    ApplyFont(preferences);
    if (verb == kCheckUpdates || verb == kCheckUpdatesSilent)
    {
        return CheckForUpdates(verb == kCheckUpdatesSilent);
    }
    if (verb == kAbout)
    {
        win32ui::AboutSpec about;
        about.title = L"About AppLauncher";
        about.rows = {
            L"AppLauncher " APP_LAUNCHER_VERSION_TEXT,
            L"\u00a9 nohuto 2026",
            L"Repository: <a href=\"https://github.com/nohuto/app-launcher\">https://github.com/nohuto/app-launcher</a>",
            L"Discord: <a href=\"https://discord.noverse.dev\">https://discord.noverse.dev</a>",
            L"Website: <a href=\"https://www.noverse.dev/\">https://www.noverse.dev/</a>",
            L"Email: <a href=\"mailto:contact@noverse.dev\">contact@noverse.dev</a>",
        };
        win32ui::ShowAbout(nullptr, about);
        return ERROR_SUCCESS;
    }
    const auto save = [&](const std::function<void(Preferences&)>& change) {
        if (!ChangePreferences(preferences_path, change, &error))
        {
            win32ui::MessageSpec message;
            message.message = error;
            win32ui::ShowMessage(GetActiveWindow(), message);
            return false;
        }
        return true;
    };

    if (verb == kChooseFont)
    {
        win32ui::FontChoice choice;
        if (win32ui::ChooseUiFont(nullptr, PreferredFont(preferences), win32ui::MessageFontLogFont(0), &choice))
        {
            save([&](Preferences& changed) {
                const Preferences defaults;
                changed.font_face = choice.use_default ? defaults.font_face : choice.font.lfFaceName;
                changed.font_size = choice.use_default ? defaults.font_size : std::clamp(win32ui::FontPointSize(choice.font), 1, kMaxFontSize);
                changed.font_weight = choice.use_default ? defaults.font_weight : choice.font.lfWeight;
                changed.font_italic = !choice.use_default && choice.font.lfItalic;
            });
        }
        return ERROR_SUCCESS;
    }

    // refreshing any window of the thread also gives the open dialog the new colors
    const HWND frame = CreateWindowExW(0, WC_STATICW, nullptr, 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
    win32ui::ShowThemePresetEditor(nullptr, presets_path, preferences.theme_preset, [&](std::wstring name) {
        const bool saved = save([&](Preferences& changed) {
            changed.theme = win32ui::ThemeMode::kCustom;
            changed.theme_preset = name;
        });
        if (saved)
        {
            win32ui::SetThemeMode(win32ui::ThemeMode::kCustom, presets_path, &name);
            win32ui::RefreshMainWindow(frame);
        }
    });
    return ERROR_SUCCESS;
}

} // namespace app_launcher
