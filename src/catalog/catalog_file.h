// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <win32ui/handle_owner.h>

#include <windows.h>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace app_launcher
{

inline constexpr uint32_t kMaxIconPixels = 256;

struct InstalledApp
{
    std::wstring id; // parsing name relative to shell:AppsFolder
    std::wstring name;
    std::vector<uint32_t> icon; // empty or a square of premultiplied BGRA pixels, top row first
};

// valid until the CatalogFile closes, id and name are null-terminated
struct CatalogEntry
{
    std::wstring_view id;
    std::wstring_view name;
    std::span<const uint32_t> icon;
};

DWORD WriteCatalog(const wchar_t* path, uint32_t icon_pixels, std::span<const InstalledApp> apps);

class CatalogFile
{
  public:
    DWORD Open(const wchar_t* path);
    void Close() noexcept;

    std::span<const CatalogEntry> entries() const noexcept
    {
        return entries_;
    }

    uint32_t icon_pixels() const noexcept
    {
        return icon_pixels_;
    }

  private:
    win32ui::UniqueNative<const void*, UnmapViewOfFile> view_;
    std::vector<CatalogEntry> entries_;
    uint32_t icon_pixels_ = 0;
};

} // namespace app_launcher
