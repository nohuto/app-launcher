// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>

namespace app_launcher
{

inline constexpr int kNoMatch = -1;

std::wstring FoldQuery(std::wstring_view text);

// 0 to 499 is added for how well the name fits, an empty query gives 0
inline constexpr int kExactMatch = 5000;
inline constexpr int kPrefixMatch = 4000;
inline constexpr int kWordMatch = 3000;     // contiguous from the start of a later word
inline constexpr int kInitialsMatch = 2000; // only word starts, "vsc" for Visual Studio Code
inline constexpr int kScatteredMatch = 1000;
int FuzzyScore(std::wstring_view folded_query, std::wstring_view name);
int AppScore(std::wstring_view folded_query, std::wstring_view name, std::wstring_view id);

} // namespace app_launcher
