// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

#include <string_view>

namespace app_launcher
{

// <icon pixels> <output file> [<current catalog>], ERROR_NO_WORK_DONE when nothing has changed
inline constexpr std::wstring_view kRefreshCatalog = L"--refresh-catalog";
inline constexpr std::wstring_view kLaunchApp = L"--launch";
inline constexpr std::wstring_view kLaunchElevated = L"--launch-elevated";
inline constexpr std::wstring_view kShowAppFile = L"--show-file";
inline constexpr std::wstring_view kOpenFile = L"--open-file";
inline constexpr std::wstring_view kEditThemes = L"--edit-themes";
inline constexpr std::wstring_view kChooseFont = L"--choose-font";
inline constexpr std::wstring_view kCheckUpdates = L"--check-updates";
inline constexpr std::wstring_view kCheckUpdatesSilent = L"--check-updates-silent";
inline constexpr std::wstring_view kAbout = L"--about";

// ERROR_CANCELLED when the user declines elevation
DWORD RunHelper();

} // namespace app_launcher
