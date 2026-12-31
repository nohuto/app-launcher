// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "check.h"
#include "catalog/catalog_file.h"

#include <win32ui/system/file_io.h>
#include <win32ui/system/paths.h>

#include <algorithm>
#include <cstring>

namespace app_launcher
{

namespace
{

void TestCatalog(const std::wstring& path)
{
    CatalogFile file;
    CHECK(WriteCatalog(path.c_str(), 28, {}) == ERROR_SUCCESS);
    CHECK(file.Open(path.c_str()) == ERROR_SUCCESS);
    CHECK(file.entries().empty() && file.icon_pixels() == 28);

    const InstalledApp apps[] = {
        {L"Package!App", L"Editor", {}},
        {L"Folder\\An app", L"\u00c9diteur \U0001f4dd", {0xff112233, 0, 0x80808080, 0xff0000ff}},
        {L"last", L"Editor", {}}
    };
    CHECK(WriteCatalog(path.c_str(), 2, apps) == ERROR_SUCCESS);
    CHECK(file.Open(path.c_str()) == ERROR_SUCCESS);
    CHECK(file.icon_pixels() == 2);
    CHECK(file.entries().size() == std::size(apps));
    if (file.entries().size() == std::size(apps))
    {
        for (size_t i = 0; i < std::size(apps); ++i)
        {
            const auto& entry = file.entries()[i];
            CHECK(entry.id == apps[i].id && entry.id.data()[entry.id.size()] == 0);
            CHECK(entry.name == apps[i].name && entry.name.data()[entry.name.size()] == 0);
            CHECK(std::ranges::equal(entry.icon, apps[i].icon));
            CHECK(reinterpret_cast<uintptr_t>(entry.icon.data()) % alignof(uint32_t) == 0);
        }
    }
    CHECK(file.Open((path + L".missing").c_str()) == ERROR_FILE_NOT_FOUND);
    CHECK(file.entries().empty() && file.icon_pixels() == 0);
}

void TestDamage(const wchar_t* path)
{
    const InstalledApp apps[] = {{L"id", L"One", {0xff000001, 0xff000002, 0xff000003, 0xff000004}}};
    CHECK(WriteCatalog(path, 2, apps) == ERROR_SUCCESS);
    std::vector<unsigned char> bytes;
    CHECK(win32ui::ReadFileBytes(path, &bytes, 1024) == ERROR_SUCCESS);
    // 16 byte header, 20 byte record, two strings, two padding bytes, four pixels
    CHECK(bytes.size() == 68);
    if (bytes.size() != 68)
    {
        return;
    }
    const std::string valid(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    CatalogFile file;
    CHECK(file.Open(path) == ERROR_SUCCESS);
    file.Close();
    const auto reject = [&](std::string_view contents) {
        CHECK(win32ui::WriteFileAtomic(path, contents) == ERROR_SUCCESS);
        CHECK(file.Open(path) == ERROR_FILE_CORRUPT);
        CHECK(file.entries().empty() && !file.icon_pixels());
        file.Close();
    };
    for (size_t size = 0; size < valid.size(); ++size)
    {
        reject(std::string_view(valid).substr(0, size));
    }

    enum Field
    {
        kMagic,
        kVersion,
        kIconPixels,
        kCount,
        kIdOffset,
        kIdLength,
        kNameOffset,
        kNameLength,
        kIconOffset
    };

    const auto corrupt = [&](Field field, uint32_t value) {
        auto damaged = valid;
        std::memcpy(damaged.data() + field * sizeof(value), &value, sizeof(value));
        reject(damaged);
    };
    corrupt(kMagic, 0);
    corrupt(kVersion, 2);
    corrupt(kIconPixels, 0);
    corrupt(kIconPixels, 65536);
    corrupt(kCount, UINT32_MAX);
    for (const auto offset : {kIdOffset, kNameOffset, kIconOffset})
    {
        corrupt(offset, UINT32_MAX);
        corrupt(offset, 4);
    }
    for (const auto length : {kIdLength, kNameLength})
    {
        corrupt(length, 0);
        corrupt(length, UINT32_MAX);
    }
    corrupt(kIdOffset, 37);
    corrupt(kNameOffset, 36);
    corrupt(kIconOffset, 51);
    auto text = valid;
    text[40] = 'x';
    reject(text);
    text = valid;
    text[44] = 0;
    reject(text);
    reject(valid + 'x');
}

} // namespace

} // namespace app_launcher

int main()
{
    std::wstring scratch;
    CHECK(win32ui::CreateTempFolder(L"app-launcher-catalog-", &scratch) == ERROR_SUCCESS);
    if (scratch.empty())
    {
        return 1;
    }
    const auto path = win32ui::JoinPath(scratch, L"catalog.bin");
    app_launcher::TestCatalog(path);
    app_launcher::TestDamage(path.c_str());
    CHECK(DeleteFileW(path.c_str()));
    CHECK(RemoveDirectoryW(scratch.c_str()));
    return g_failures != 0;
}
