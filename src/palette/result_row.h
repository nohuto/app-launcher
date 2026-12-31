// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <windows.h>

#include <cstdint>
#include <span>
#include <string_view>

namespace app_launcher
{

struct ResultRow
{
    std::wstring_view name;
    std::span<const uint32_t> icon;
    uint32_t icon_pixels = 0;
};

int ResultRowHeight(UINT dpi, int line_height) noexcept;
int ResultIconPixels(UINT dpi) noexcept;
void DrawResultRow(HDC dc, const RECT& bounds, const ResultRow& row, HFONT font, UINT dpi, bool selected);

} // namespace app_launcher
