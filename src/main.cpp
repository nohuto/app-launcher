// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "helper/shell_launch.h"
#include "palette/palette_window.h"

#include <win32ui/system/app_runtime.h>
#include <win32ui/system/error_text.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command_line, int)
{
    win32ui::HardenProcess();
    // only the helper gets arguments, parsing them would load shell32
    if (*command_line)
    {
        return static_cast<int>(app_launcher::RunHelper());
    }
    const int error = app_launcher::RunPalette(instance);
    if (error)
    {
        MessageBoxW(nullptr, win32ui::FormatWin32Error(error).c_str(), L"app-launcher", MB_ICONERROR);
    }
    return error;
}
