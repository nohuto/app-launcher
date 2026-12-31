// Copyright (C) 2026 nohuto
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cstdio>

inline int g_failures = 0;

#define CHECK(expression)                                                                 \
    do                                                                                    \
    {                                                                                     \
        if (!(expression))                                                                \
        {                                                                                 \
            ++g_failures;                                                                 \
            std::fprintf(stderr, "%s(%d): FAILED %s\n", __FILE__, __LINE__, #expression); \
        }                                                                                 \
    } while (false)
