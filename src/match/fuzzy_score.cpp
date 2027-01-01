// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "match/fuzzy_score.h"

#include <win32ui/system/paths.h>
#include <win32ui/system/strings.h>

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <vector>

namespace app_launcher
{

namespace
{

int WithoutAccents(std::wstring_view text, wchar_t* out)
{
    const int length = static_cast<int>(text.size());
    const int size = LCMapStringW(LOCALE_INVARIANT, NORM_IGNORENONSPACE, text.data(), length, out, length);
    // Windows keeps the comma of the Romanian letters and gives the final sigma no capital
    constexpr std::wstring_view kKept = L"ȘșȚțς";
    constexpr std::wstring_view kPlain = L"SsTtσ";
    for (int i = 0; i < size; ++i)
    {
        if (const size_t kept = kKept.find(out[i]); kept != kKept.npos)
        {
            out[i] = kPlain[kept];
        }
    }
    return size;
}

int Score(std::wstring_view query, std::wstring_view name, wchar_t* letters, WORD* starts)
{
    const int length = WithoutAccents(name, letters);
    if (length == 0)
    {
        return kNoMatch;
    }
    GetStringTypeW(CT_CTYPE1, letters, length, starts);

    size_t size = 0;
    WORD previous = 0;
    for (int i = 0; i < length; ++i)
    {
        const WORD type = starts[i];
        if (!(type & C1_SPACE))
        {
            const bool next_lower = i + 1 < length && (starts[i + 1] & C1_LOWER);
            const bool capital = (type & C1_UPPER) && ((previous & C1_LOWER) || next_lower);
            letters[size] = letters[i];
            starts[size] = capital || (type & ~previous & (C1_ALPHA | C1_DIGIT));
            ++size;
        }
        previous = type;
    }
    if (size < query.size())
    {
        return kNoMatch;
    }
    CharLowerBuffW(letters, static_cast<DWORD>(size));
    const std::wstring_view text(letters, size);
    const int fit = 499 - static_cast<int>(std::min<size_t>(size - query.size(), 499));
    if (text.starts_with(query))
    {
        return (size == query.size() ? kExactMatch : kPrefixMatch) + fit;
    }

    bool consecutive = false;
    for (size_t pos = text.find(query); pos != text.npos; pos = text.find(query, pos + 1))
    {
        if (starts[pos])
        {
            return kWordMatch + fit;
        }
        consecutive = true;
    }

    size_t initials = 0;
    size_t matched = 0;
    for (size_t i = 0; i < size; ++i)
    {
        if (starts[i] && text[i] == query[initials])
        {
            if (++initials == query.size())
            {
                return kInitialsMatch + fit;
            }
        }
        if (matched < query.size() && text[i] == query[matched])
        {
            ++matched;
        }
    }
    if (matched != query.size())
    {
        return kNoMatch;
    }
    // more than half of 499 + LaunchHistory::kMaxWeight, so a substring stays ahead of scattered letters
    constexpr int kConsecutiveBonus = 320;
    return kScatteredMatch + (consecutive ? kConsecutiveBonus : 0) + std::max(0, fit - kConsecutiveBonus);
}

} // namespace

std::wstring FoldQuery(std::wstring_view text)
{
    if (text.empty())
    {
        return {};
    }
    // removing the dot from İ can leave a capital I, so lowercase last
    std::wstring result(text.size(), L'\0');
    result.resize(WithoutAccents(text, result.data()));
    std::erase_if(result, [](wchar_t ch) { return std::iswspace(ch); });
    return win32ui::ToLowerText(result);
}

int FuzzyScore(std::wstring_view folded_query, std::wstring_view name)
{
    if (folded_query.empty())
    {
        return 0;
    }
    if (name.size() < folded_query.size())
    {
        return kNoMatch;
    }
    constexpr size_t kLocalLength = 128;
    if (name.size() <= kLocalLength)
    {
        wchar_t letters[kLocalLength];
        WORD starts[kLocalLength];
        return Score(folded_query, name, letters, starts);
    }
    std::wstring letters(name.size(), L'\0');
    std::vector<WORD> starts(name.size());
    return Score(folded_query, name, letters.data(), starts.data());
}

int AppScore(std::wstring_view folded_query, std::wstring_view name, std::wstring_view id)
{
    const int score = FuzzyScore(folded_query, name);
    if (!win32ui::HasFileExtension(id, L".exe"))
    {
        return score;
    }
    const int exe_score = FuzzyScore(folded_query, win32ui::FileBaseName(id));
    return exe_score < kPrefixMatch ? score : std::max(score, exe_score - (kExactMatch - kPrefixMatch));
}

} // namespace app_launcher
