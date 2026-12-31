// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "check.h"
#include "match/fuzzy_score.h"
#include "match/launch_history.h"

namespace app_launcher
{

namespace
{

void CheckBand(std::wstring_view query, std::wstring_view name, int band)
{
    const int score = FuzzyScore(FoldQuery(query), name);
    CHECK(score >= band && score <= band + 499);
}

void TestFolding()
{
    CHECK(FoldQuery(L"  Édi\tTEUR\u00a0de\nTeXte  ") == L"editeurdetexte");
    CHECK(FoldQuery(L"e\u0301COLE") == L"ecole");
    CHECK(FoldQuery(L"C++") == L"c++");
    CHECK(FoldQuery(L"").empty());
    CHECK(FuzzyScore(L"a", L"") == kNoMatch);
    CheckBand(L"resume", L"RéSuMé", kExactMatch);
    CheckBand(L"RÉSUMÉ", L"Re\u0301sume\u0301", kExactMatch);
    CheckBand(L"İ", L"i", kExactMatch);
    CheckBand(L"stiri", L"Știri", kExactMatch);
    CheckBand(L"HĂRȚI", L"Hărți", kExactMatch);
    CheckBand(L"ΡΥΘΜΙΣΕΙΣ", L"Ρυθμίσεις", kExactMatch);
    CheckBand(L"V isualStudio", L"visual\u2003STUDIO", kExactMatch);
    CheckBand(L"пуск", L"ПУСК", kExactMatch);
}

void TestRanking()
{
    CheckBand(L"vsc", L"VSC", kExactMatch);
    CheckBand(L"vsc", L"VSCode", kPrefixMatch);
    CheckBand(L"vsc", L"Editor VSC", kWordMatch);
    CheckBand(L"vsc", L"Visual Studio Code", kInitialsMatch);
    CheckBand(L"vsc", L"devscript", kScatteredMatch);
    CHECK(FuzzyScore(L"vsc", L"devscript editor") > FuzzyScore(L"vsc", L"devicesync"));
    CHECK(FuzzyScore(L"vsc", L"devscript" + std::wstring(500, L'x')) > FuzzyScore(L"vsc", L"vxsc") + LaunchHistory::kMaxWeight);
    CHECK(FuzzyScore(L"note", L"Notepad") > FuzzyScore(L"note", L"Notepad Plus"));
    CHECK(FuzzyScore(L"vs", L"Visual Studio") > FuzzyScore(L"vs", L"Visual Studio Code"));
    CHECK(FuzzyScore(L"vcs", L"Visual Studio Code") == kNoMatch);

    CheckBand(L"vsc", L"VisualStudioCode", kInitialsMatch);
    CheckBand(L"p7z", L"PowerShell7-Zip", kInitialsMatch);
    CheckBand(L"paint", L"3D-Paint", kWordMatch);
    CheckBand(L"tools", L"XMLTools", kWordMatch);
    CheckBand(L"202", L"Office2026", kWordMatch);
    CheckBand(L"cafe", L"Find_Café", kWordMatch);
    CheckBand(L"vs", L"devs VS", kWordMatch);
    CheckBand(L"vs", L"devs Visual Studio", kInitialsMatch);
    CheckBand(L"vsc", L"Vowels Simple Code", kInitialsMatch);
    CheckBand(L"aa", L"Banana App", kScatteredMatch);
    // longer than the buffers on the stack
    CheckBand(L"zed", std::wstring(127, L'é') + L"Zed", kWordMatch);
}

} // namespace

} // namespace app_launcher

int main()
{
    app_launcher::TestFolding();
    app_launcher::TestRanking();
    return g_failures != 0;
}
