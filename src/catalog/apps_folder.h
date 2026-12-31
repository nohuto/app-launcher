// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "catalog/catalog_file.h"

namespace app_launcher
{

// needs COM, so only the helper may call this
// apps in known keep their icon, loading one takes far longer than listing all names
DWORD ListInstalledApps(uint32_t icon_pixels, std::span<const CatalogEntry> known, std::vector<InstalledApp>* apps);

} // namespace app_launcher
