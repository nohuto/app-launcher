// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "helper/update_check.h"

#include "preferences/preferences.h"

#include <win32ui/main_window.h>
#include <win32ui/system/update_checker.h>
#include <win32ui/theme/theme.h>
#include <win32ui/window.h>
#include <win32ui/window_metrics.h>

#include <dwmapi.h>

namespace app_launcher
{

namespace
{

constexpr UINT kUpdateMessage = WM_APP + 1;

struct UpdateWindow
{
    LRESULT Handle(UINT message, WPARAM wparam, LPARAM lparam);
    void ShowStatus(const std::wstring& text);

    HWND window = nullptr;
    win32ui::UpdateChecker updates;
    bool downloading = false;
};

LRESULT UpdateWindow::Handle(UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case kUpdateMessage:
        updates.Apply(lparam);
        // the setup closes this process when it replaces the exe
        if (!downloading && !(updates.SetupPending() && updates.StartSetup()))
        {
            DestroyWindow(window);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void UpdateWindow::ShowStatus(const std::wstring& text)
{
    downloading = !text.empty();
    SetWindowTextW(window, text.c_str());
    ShowWindow(window, downloading ? SW_SHOWNOACTIVATE : SW_HIDE);
}

} // namespace

DWORD CheckForUpdates(bool silent)
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    constexpr wchar_t kClass[] = L"app-launcher.Updates";
    constexpr DWORD kStyle = WS_POPUP | WS_CAPTION;
    POINT cursor = {};
    GetCursorPos(&cursor);
    MONITORINFO display = {sizeof(display)};
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &display);
    const RECT& work = display.rcWork;
    UpdateWindow owner;
    if (win32ui::RegisterWindowClass(instance, kClass, &win32ui::ObjectWindowProc<UpdateWindow, &UpdateWindow::window, &UpdateWindow::Handle>, 1) != ERROR_SUCCESS ||
        !CreateWindowExW(WS_EX_TOPMOST, kClass, nullptr, kStyle, work.left, work.top, 0, 0, nullptr, nullptr, instance, &owner))
    {
        return GetLastError();
    }
    const UINT dpi = win32ui::WindowDpi(owner.window);
    RECT frame = {0, 0, win32ui::Scale(420, dpi), 0};
    AdjustWindowRectExForDpi(&frame, kStyle, FALSE, WS_EX_TOPMOST, dpi);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    SetWindowPos(owner.window, nullptr, (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    const BOOL dark = win32ui::ThemeDark();
    DwmSetWindowAttribute(owner.window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    owner.updates.Attach(owner.window, {
                                           .app = L"AppLauncher",
                                           .repository = L"nohuto/app-launcher",
                                           .version = APP_LAUNCHER_VERSION_TEXT,
                                           .uninstall_key = kUninstallKey,
                                           .message = kUpdateMessage,
                                           .status = [&](const std::wstring& text) { owner.ShowStatus(text); },
                                           .setup_arguments = [] { return std::wstring(L"/CLOSEAPPLICATIONS"); },
                                       });
    owner.updates.Check(silent);
    MSG message = {};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        DispatchMessageW(&message);
    }
    return ERROR_SUCCESS;
}

} // namespace app_launcher
