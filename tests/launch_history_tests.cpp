// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "check.h"
#include "match/fuzzy_score.h"
#include "match/launch_history.h"

#include <win32ui/handle_owner.h>
#include <win32ui/json/writer.h>
#include <win32ui/system/file_io.h>
#include <win32ui/system/paths.h>

#include <algorithm>

namespace app_launcher
{

namespace
{

constexpr uint64_t kHalfLife = 14 * 24 * 60 * 60;

void TestHistory(const std::wstring& path)
{
    constexpr std::wstring_view id = L"Éditeur\\\"文書\"";
    LaunchHistory history;
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(win32ui::IsMissing(path.c_str()));
    CHECK(history.Weight(id, 0) == 0);
    CHECK(history.Record(id, 0) == ERROR_SUCCESS);
    const int first = history.Weight(id, 0);
    CHECK(first > 0 && first <= LaunchHistory::kMaxWeight);
    CHECK(history.Weight(id, kHalfLife) == first / 2);
    CHECK(history.Weight(id, 2 * kHalfLife) == first / 4);
    CHECK(history.Weight(id, UINT64_MAX) == 0);
    CHECK(history.Record(L"other", 0) == ERROR_SUCCESS);
    CHECK(history.Record(id, kHalfLife) == ERROR_SUCCESS);
    const int second = history.Weight(id, kHalfLife);
    CHECK(second > first);
    CHECK(history.Weight(id, 0) == second);
    CHECK(FuzzyScore(L"cat", L"Catalog") + LaunchHistory::kMaxWeight < FuzzyScore(L"cat", L"Cat"));

    LaunchHistory saved;
    CHECK(saved.Load(path) == ERROR_SUCCESS);
    CHECK(saved.Weight(id, kHalfLife) == second);
    CHECK(saved.Weight(L"other", kHalfLife) == first / 2);
}

void TestLimit(const std::wstring& path)
{
    LaunchHistory history;
    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), LR"([{"id":"most","count":4294967295,"last":0}])") == ERROR_SUCCESS);
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(history.Weight(L"most", 0) == LaunchHistory::kMaxWeight);
}

void TestDamage(const std::wstring& path)
{
    LaunchHistory history;
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(history.Record(L"previous", 0) == ERROR_SUCCESS);
    for (const auto* damaged : {
             L"",
             L"{}",
             L"[] extra",
             LR"([{"id":"a","count":1,"last":0},)",
             LR"([{"id":"a","count":1}])",
             LR"([{"id":"a\u0000b","count":1,"last":0}])",
             LR"([{"id":"a","count":4294967296,"last":0}])",
             LR"([{"id":"a","count":1,"last":0},{"id":"a","count":2,"last":1}])"
         })
    {
        CHECK(win32ui::WriteTextFileAtomic(path.c_str(), damaged) == ERROR_SUCCESS);
        CHECK(history.Load(path) == ERROR_INVALID_DATA);
        CHECK(history.Weight(L"previous", 0) == 0);
        std::wstring text;
        CHECK(win32ui::ReadTextFile(path.c_str(), &text, 1024) == ERROR_SUCCESS);
        CHECK(text == damaged);
    }
    CHECK(win32ui::WriteFileAtomic(path.c_str(), "[{\"id\":\"\xff\",\"count\":1,\"last\":0}]") == ERROR_SUCCESS);
    CHECK(history.Load(path) == ERROR_INVALID_DATA);
    CHECK(history.Record(L"new", 0) == ERROR_SUCCESS);
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(history.Weight(L"new", 0) > 0);
}

void TestLocked(const std::wstring& path)
{
    LaunchHistory history;
    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), LR"([{"id":"kept","count":3,"last":0}])") == ERROR_SUCCESS);
    {
        const win32ui::UniqueFile lock(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr));
        CHECK(lock);
        CHECK(history.Load(path) == ERROR_SHARING_VIOLATION);
        CHECK(history.Record(L"new", 0) == ERROR_SHARING_VIOLATION);
    }
    CHECK(history.Record(L"new", 0) == ERROR_SUCCESS);
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(history.Weight(L"kept", 0) > history.Weight(L"new", 0) && history.Weight(L"new", 0) > 0);
}

void TestEviction(const std::wstring& path)
{
    win32ui::JsonWriter writer;
    writer.BeginArray({});
    for (uint64_t i = 0; i < 512; ++i)
    {
        writer.BeginObject();
        writer.String(L"id", std::to_wstring(i));
        writer.Unsigned(L"count", i == 0 ? 100 : 1);
        writer.Unsigned(L"last", std::min<uint64_t>(i, 2) * kHalfLife);
        writer.End();
    }
    writer.End();
    CHECK(win32ui::WriteTextFileAtomic(path.c_str(), writer.Take()) == ERROR_SUCCESS);
    LaunchHistory history;
    constexpr uint64_t now = 2 * kHalfLife;
    CHECK(history.Load(path) == ERROR_SUCCESS);
    CHECK(history.Weight(L"0", now) > history.Weight(L"1", now));
    CHECK(history.Weight(L"1", now) > 0);
    CHECK(history.Record(L"512", now) == ERROR_SUCCESS);
    CHECK(history.Weight(L"1", now) == 0);
    CHECK(history.Load(path) == ERROR_SUCCESS);
    int kept = 0;
    for (int i = 0; i <= 512; ++i)
    {
        kept += history.Weight(std::to_wstring(i), now) > 0;
    }
    CHECK(kept == 512);
    CHECK(history.Weight(L"1", now) == 0);
}

} // namespace

} // namespace app_launcher

int main()
{
    std::wstring scratch;
    CHECK(win32ui::CreateTempFolder(L"app-launcher-history-", &scratch) == ERROR_SUCCESS);
    if (scratch.empty())
    {
        return 1;
    }
    const auto path = win32ui::JoinPath(scratch, L"history.json");
    app_launcher::TestHistory(path);
    app_launcher::TestLimit(path);
    app_launcher::TestDamage(path);
    app_launcher::TestLocked(path);
    app_launcher::TestEviction(path);
    CHECK(DeleteFileW(path.c_str()));
    CHECK(RemoveDirectoryW(scratch.c_str()));
    return g_failures != 0;
}
