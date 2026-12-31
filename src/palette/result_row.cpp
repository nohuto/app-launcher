// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "palette/result_row.h"

#include <win32ui/gdi/gdi_cache.h>
#include <win32ui/handle_owner.h>
#include <win32ui/theme/palette.h>
#include <win32ui/window_metrics.h>

#include <algorithm>
#include <cstring>

namespace app_launcher
{

namespace
{

void DrawAppIcon(HDC dc, int x, int y, int size, const ResultRow& row)
{
    // kept, a new bitmap for every icon took about a sixth of the time for scrolling
    static win32ui::UniqueNative<HDC, DeleteDC> source;
    static win32ui::UniqueGdiObject<HBITMAP> bitmap;
    static void* bits = nullptr;
    static int side = 0;
    if (const int pixels = static_cast<int>(row.icon_pixels); pixels != side)
    {
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), pixels, -pixels, 1, 32, BI_RGB};
        source.reset(CreateCompatibleDC(dc));
        bitmap.reset(CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0));
        side = source && bitmap && SelectObject(source.get(), bitmap.get()) ? pixels : 0;
    }
    if (side)
    {
        // the last icon can still be waiting to be drawn from the same pixels
        GdiFlush();
        std::memcpy(bits, row.icon.data(), row.icon.size_bytes());
        GdiAlphaBlend(dc, x, y, size, size, source.get(), 0, 0, side, side, {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    }
}

} // namespace

int ResultRowHeight(UINT dpi, int line_height) noexcept
{
    // LB_SETITEMHEIGHT accepts at most 255 pixels
    return std::min(std::max(win32ui::Scale(44, dpi), line_height + win32ui::Scale(12, dpi)), 255);
}

int ResultIconPixels(UINT dpi) noexcept
{
    return win32ui::Scale(28, dpi);
}

void DrawResultRow(HDC dc, const RECT& bounds, const ResultRow& row, HFONT font, UINT dpi, bool selected)
{
    const auto& colors = win32ui::CurrentThemeColors();
    const int padding = win32ui::Scale(12, dpi);
    const int size = ResultIconPixels(dpi);
    const int top = bounds.top + (bounds.bottom - bounds.top - size) / 2;
    FillRect(dc, &bounds, win32ui::CachedBrush(selected ? colors.selection : colors.background));
    if (!row.icon.empty())
    {
        DrawAppIcon(dc, bounds.left + padding, top, size, row);
    }

    RECT text = {bounds.left + size + 2 * padding, bounds.top, bounds.right - padding, bounds.bottom};
    const int saved = SaveDC(dc);
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, selected ? colors.selection_text : colors.text);
    DrawTextW(dc, row.name.data(), static_cast<int>(row.name.size()), &text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    RestoreDC(dc, saved);
}

} // namespace app_launcher
