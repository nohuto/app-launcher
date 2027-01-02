// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "catalog/apps_folder.h"

#include <win32ui/system/error_text.h>
#include <win32ui/system/strings.h>

#include <shlobj.h>

#include <algorithm>

namespace app_launcher
{

namespace
{

bool ListedBefore(std::wstring_view left_name, std::wstring_view left_id, std::wstring_view right_name, std::wstring_view right_id)
{
    const int order = win32ui::CompareInsensitive(left_name, right_name);
    return order == 0 ? left_id < right_id : order < 0;
}

std::vector<uint32_t> AppIcon(IShellItem* item, HDC dc, LONG side)
{
    win32ui::UniqueCom<IShellItemImageFactory> factory;
    win32ui::UniqueGdiObject<HBITMAP> bitmap;
    BITMAP source = {};
    if (!dc || FAILED(item->QueryInterface(IID_PPV_ARGS(factory.put()))) ||
        FAILED(factory.get()->GetImage({side, side}, SIIGBF_ICONONLY | SIIGBF_SCALEUP, bitmap.put())) ||
        !GetObjectW(bitmap.get(), sizeof(source), &source) || source.bmWidth != side || source.bmHeight != side)
    {
        return {};
    }
    BITMAPINFO info = {};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), side, -side, 1, 32, BI_RGB};
    std::vector<uint32_t> pixels(static_cast<size_t>(side) * side);
    if (GetDIBits(dc, bitmap.get(), 0, side, pixels.data(), &info, DIB_RGB_COLORS) != side)
    {
        return {};
    }
    // shell icons arrive with straight alpha
    for (auto& pixel : pixels)
    {
        const uint32_t alpha = pixel >> 24;
        const auto scale = [alpha](uint32_t channel) { return ((channel & 255) * alpha + 127) / 255; };
        pixel = (alpha << 24) | (scale(pixel >> 16) << 16) | (scale(pixel >> 8) << 8) | scale(pixel);
    }
    return pixels;
}

} // namespace

DWORD ListInstalledApps(uint32_t icon_pixels, std::span<const CatalogEntry> known, std::vector<InstalledApp>* apps)
{
    apps->clear();
    if (icon_pixels == 0 || icon_pixels > kMaxIconPixels)
    {
        return ERROR_INVALID_PARAMETER;
    }
    win32ui::UniqueCoTask<PIDLIST_ABSOLUTE> parent;
    win32ui::UniqueCom<IShellFolder> folder;
    win32ui::UniqueCom<IEnumIDList> items;
    HRESULT hr = SHGetKnownFolderIDList(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, parent.put());
    if (SUCCEEDED(hr))
    {
        hr = SHBindToObject(nullptr, parent.get(), nullptr, IID_PPV_ARGS(folder.put()));
    }
    if (SUCCEEDED(hr))
    {
        hr = folder.get()->EnumObjects(nullptr, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, items.put());
    }
    if (hr != S_OK)
    {
        return win32ui::Win32FromHResult(hr);
    }

    const win32ui::UniqueNative<HDC, DeleteDC> dc(CreateCompatibleDC(nullptr));
    win32ui::UniqueCoTask<PITEMID_CHILD> child;
    while ((hr = items.get()->Next(1, child.put(), nullptr)) == S_OK)
    {
        // one item at a time, so a broken shortcut cant end the list
        win32ui::UniqueCom<IShellItem> item;
        win32ui::UniqueCoTask<PWSTR> id;
        win32ui::UniqueCoTask<PWSTR> name;
        if (FAILED(SHCreateItemWithParent(parent.get(), folder.get(), child.get(), IID_PPV_ARGS(item.put()))) ||
            FAILED(item.get()->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, id.put())) || !id || !*id.get() ||
            FAILED(item.get()->GetDisplayName(SIGDN_NORMALDISPLAY, name.put())) || !name || !*name.get())
        {
            continue;
        }
        InstalledApp app{id.get(), name.get(), {}};
        const auto entry = std::ranges::partition_point(known, [&](const CatalogEntry& other) { return ListedBefore(other.name, other.id, app.name, app.id); });
        if (entry != known.end() && entry->id == app.id && entry->name == app.name && !entry->icon.empty())
        {
            app.icon.assign(entry->icon.begin(), entry->icon.end());
        }
        else
        {
            app.icon = AppIcon(item.get(), dc.get(), static_cast<LONG>(icon_pixels));
        }
        apps->push_back(std::move(app));
    }
    if (FAILED(hr))
    {
        return win32ui::Win32FromHResult(hr);
    }
    std::ranges::sort(*apps, [](const InstalledApp& left, const InstalledApp& right) { return ListedBefore(left.name, left.id, right.name, right.id); });
    return ERROR_SUCCESS;
}

} // namespace app_launcher
