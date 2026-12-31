// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "match/launch_history.h"

#include <win32ui/json/reader.h>
#include <win32ui/json/writer.h>
#include <win32ui/system/file_io.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace app_launcher
{

namespace
{

constexpr size_t kMaxApps = 512;
constexpr int kMaxFileBytes = 1024 * 1024;

int LaunchWeight(uint32_t count, uint64_t last, uint64_t now) noexcept
{
    constexpr double kHalfLife = 14 * 24 * 60 * 60;
    const uint64_t age = now > last ? now - last : 0;
    const double points = (LaunchHistory::kMaxWeight + 1.0) * count / (count + 7.0);
    return static_cast<int>(points * std::exp2(-static_cast<double>(age) / kHalfLife));
}

} // namespace

DWORD LaunchHistory::Load(std::wstring path)
{
    path_ = std::move(path);
    unread_ = false;
    apps_.clear();
    std::wstring text;
    const DWORD error = win32ui::ReadTextFile(path_.c_str(), &text, kMaxFileBytes, false);
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
    {
        return ERROR_SUCCESS;
    }
    if (error != ERROR_SUCCESS)
    {
        const DWORD result = error == ERROR_FILE_TOO_LARGE ? ERROR_INVALID_DATA : error;
        // a damaged file can be replaced, one that is only locked cant
        unread_ = result != ERROR_INVALID_DATA;
        return result;
    }

    win32ui::JsonReader reader(text);
    const bool ok = reader.Array([&] {
        if (apps_.size() == kMaxApps)
        {
            return false;
        }
        Launches app;
        uint64_t count = 0;
        bool have_last = false;
        const bool valid = reader.Object([&](std::wstring_view key) {
            if (key == L"id" && app.app_id.empty())
            {
                return reader.String(&app.app_id) && !app.app_id.empty() && app.app_id.find(L'\0') == std::wstring::npos;
            }
            if (key == L"count" && !count)
            {
                return reader.Unsigned(&count) && count > 0 && count <= UINT32_MAX;
            }
            if (key == L"last" && !have_last)
            {
                have_last = true;
                return reader.Unsigned(&app.last);
            }
            return false;
        });
        if (!valid || app.app_id.empty() || !count || !have_last)
        {
            return false;
        }
        app.count = static_cast<uint32_t>(count);
        apps_.push_back(std::move(app));
        return true;
    });
    std::ranges::sort(apps_, {}, &Launches::app_id);
    if (!ok || !reader.End() || std::ranges::adjacent_find(apps_, {}, &Launches::app_id) != apps_.end())
    {
        apps_.clear();
        return ERROR_INVALID_DATA;
    }
    return ERROR_SUCCESS;
}

DWORD LaunchHistory::Record(std::wstring_view app_id, uint64_t now)
{
    // saving without the launches in the unread file would delete them
    if (unread_)
    {
        const DWORD error = Load(path_);
        if (unread_)
        {
            return error;
        }
    }
    auto app = std::ranges::lower_bound(apps_, app_id, {}, &Launches::app_id);
    if (app == apps_.end() || app->app_id != app_id)
    {
        app = apps_.insert(app, Launches{std::wstring(app_id)});
    }
    if (app->count < UINT32_MAX)
    {
        ++app->count;
    }
    app->last = now;
    if (apps_.size() > kMaxApps)
    {
        apps_.erase(std::ranges::min_element(apps_, {}, [now](const Launches& item) {
            return std::pair{LaunchWeight(item.count, item.last, now), item.last};
        }));
    }

    win32ui::JsonWriter writer;
    writer.BeginArray({});
    for (const Launches& item : apps_)
    {
        writer.BeginObject();
        writer.String(L"id", item.app_id);
        writer.Unsigned(L"count", item.count);
        writer.Unsigned(L"last", item.last);
        writer.End();
    }
    writer.End();
    return win32ui::WriteTextFileAtomic(path_.c_str(), writer.Take());
}

int LaunchHistory::Weight(std::wstring_view app_id, uint64_t now) const noexcept
{
    const auto app = std::ranges::lower_bound(apps_, app_id, {}, &Launches::app_id);
    return app != apps_.end() && app->app_id == app_id ? LaunchWeight(app->count, app->last, now) : 0;
}

} // namespace app_launcher
