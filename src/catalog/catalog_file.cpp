// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "catalog/catalog_file.h"

#include <win32ui/system/file_io.h>
#include <win32ui/system/paths.h>

#include <cstring>
#include <utility>

namespace app_launcher
{

namespace
{

constexpr uint32_t kMagic = 0x53505041;
constexpr uint32_t kVersion = 1;
constexpr size_t kMaxBytes = 128 * 1024 * 1024;
constexpr size_t kMaxChars = 32767;
constexpr size_t kMaxApps = 16384;

struct Header
{
    uint32_t magic;
    uint32_t version;
    uint32_t icon_pixels;
    uint32_t count;
};

struct Text
{
    uint32_t offset;
    uint32_t length;
};

struct Record
{
    Text id;
    Text name;
    uint32_t icon;
};

size_t AlignIcon(size_t offset)
{
    return (offset + 3) & ~size_t{3};
}

Text AppendText(std::string& bytes, const std::wstring& text)
{
    const Text field{static_cast<uint32_t>(bytes.size()), static_cast<uint32_t>(text.size())};
    bytes.append(reinterpret_cast<const char*>(text.c_str()), (text.size() + 1) * sizeof(wchar_t));
    return field;
}

} // namespace

DWORD WriteCatalog(const wchar_t* path, uint32_t icon_pixels, std::span<const InstalledApp> apps)
{
    if (apps.size() > kMaxApps || icon_pixels == 0 || icon_pixels > kMaxIconPixels)
    {
        return ERROR_INVALID_PARAMETER;
    }
    const Header header{kMagic, kVersion, icon_pixels, static_cast<uint32_t>(apps.size())};
    std::string bytes(sizeof(header) + apps.size() * sizeof(Record), '\0');
    std::memcpy(bytes.data(), &header, sizeof(header));
    size_t table = sizeof(header);
    for (const auto& app : apps)
    {
        if (app.id.size() > kMaxChars || app.name.size() > kMaxChars)
        {
            return ERROR_FILE_TOO_LARGE;
        }
        Record record{AppendText(bytes, app.id), AppendText(bytes, app.name), 0};
        if (!app.icon.empty())
        {
            bytes.resize(AlignIcon(bytes.size()));
            record.icon = static_cast<uint32_t>(bytes.size());
            bytes.append(reinterpret_cast<const char*>(app.icon.data()), app.icon.size() * sizeof(uint32_t));
        }
        if (bytes.size() > kMaxBytes)
        {
            return ERROR_FILE_TOO_LARGE;
        }
        std::memcpy(bytes.data() + table, &record, sizeof(record));
        table += sizeof(record);
    }
    return win32ui::WriteFileAtomic(path, bytes);
}

DWORD CatalogFile::Open(const wchar_t* path)
{
    Close();
    const win32ui::UniqueFile file(CreateFileW(win32ui::ExtendedPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    LARGE_INTEGER length = {};
    if (!file || !GetFileSizeEx(file.get(), &length))
    {
        return GetLastError();
    }
    const auto size = static_cast<uint64_t>(length.QuadPart);
    if (size < sizeof(Header) || size > kMaxBytes)
    {
        return ERROR_FILE_CORRUPT;
    }
    const win32ui::UniqueHandle mapping(CreateFileMappingW(file.get(), nullptr, PAGE_READONLY, 0, 0, nullptr));
    if (!mapping)
    {
        return GetLastError();
    }
    decltype(view_) view(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 0));
    if (!view)
    {
        return GetLastError();
    }

    const auto* data = static_cast<const char*>(view.get());
    Header header;
    std::memcpy(&header, data, sizeof(header));
    if (header.magic != kMagic || header.version != kVersion || header.icon_pixels == 0 || header.icon_pixels > kMaxIconPixels ||
        header.count > kMaxApps || header.count > (size - sizeof(header)) / sizeof(Record))
    {
        return ERROR_FILE_CORRUPT;
    }
    const size_t pixels = static_cast<size_t>(header.icon_pixels) * header.icon_pixels;
    size_t cursor = sizeof(header) + header.count * sizeof(Record);
    // only the order of WriteCatalog is valid, so fields cant overlap
    const auto read_text = [&](Text field) -> std::wstring_view {
        if (field.offset != cursor || !field.length || field.length > kMaxChars || field.length >= (size - cursor) / sizeof(wchar_t))
        {
            return {};
        }
        const auto* text = reinterpret_cast<const wchar_t*>(data + cursor);
        const std::wstring_view value(text, field.length);
        if (text[field.length] != L'\0' || value.find(L'\0') != value.npos)
        {
            return {};
        }
        cursor += (field.length + 1) * sizeof(wchar_t);
        return value;
    };

    std::vector<CatalogEntry> entries(header.count);
    size_t table = sizeof(header);
    for (auto& entry : entries)
    {
        Record record;
        std::memcpy(&record, data + table, sizeof(record));
        table += sizeof(record);
        entry.id = read_text(record.id);
        entry.name = read_text(record.name);
        if (entry.id.empty() || entry.name.empty())
        {
            return ERROR_FILE_CORRUPT;
        }
        if (record.icon)
        {
            cursor = AlignIcon(cursor);
            if (record.icon != cursor || cursor > size || pixels > (size - cursor) / sizeof(uint32_t))
            {
                return ERROR_FILE_CORRUPT;
            }
            entry.icon = {reinterpret_cast<const uint32_t*>(data + cursor), pixels};
            cursor += entry.icon.size_bytes();
        }
    }
    if (cursor != size)
    {
        return ERROR_FILE_CORRUPT;
    }
    entries_ = std::move(entries);
    view_ = std::move(view);
    icon_pixels_ = header.icon_pixels;
    return ERROR_SUCCESS;
}

void CatalogFile::Close() noexcept
{
    entries_.clear();
    view_.reset();
    icon_pixels_ = 0;
}

} // namespace app_launcher
