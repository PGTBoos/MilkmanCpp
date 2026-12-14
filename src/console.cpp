// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#include "console.h"
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif
#include <cstdio>

static bool useColor = true;

// ANSI foreground codes, index = ConsoleColor. Background code is foreground + 10.
// Dark colors are the normal 30-37 range, bright ones the 90-97 range.
static const int ansiForeground[] =
{
    30, // Black
    34, // DarkBlue
    32, // DarkGreen
    36, // DarkCyan
    31, // DarkRed
    35, // DarkMagenta
    33, // DarkYellow
    37, // Gray
    90, // DarkGray
    94, // Blue
    92, // Green
    96, // Cyan
    91, // Red
    95, // Magenta
    93, // Yellow
    97  // White
};

void ConsoleInit()
{
    useColor = isatty(fileno(stdout)) != 0;
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(out, &mode))
    {
        SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    SetConsoleOutputCP(CP_UTF8);

    // set larger console size and buffer (same idea as the C# version: 80% width, max height, 900 lines)
    // best effort, Windows Terminal ignores this, the classic console host honours it
    COORD largest = GetLargestConsoleWindowSize(out);
    if (largest.X > 0 && largest.Y > 0)
    {
        COORD buffer = { largest.X, 900 };
        SetConsoleScreenBufferSize(out, buffer);
        SMALL_RECT window = { 0, 0, (SHORT)(largest.X * 0.8 - 1), (SHORT)(largest.Y - 1) };
        SetConsoleWindowInfo(out, TRUE, &window);
    }
#endif
}

void ConsoleSetColor(bool on)
{
    useColor = on;
}

void ConsoleClear()
{
    if (!useColor) return;
    std::cout << "\x1b[2J\x1b[H" << std::flush;
}

void ConsoleReset()
{
    if (!useColor) return;
    std::cout << "\x1b[0m" << std::flush;
}

void WriteColor(const std::string& s, ConsoleColor foreground, ConsoleColor background)
{
    if (!useColor)
    {
        std::cout << s << std::flush;
        return;
    }
    std::cout << "\x1b[" << ansiForeground[(int)foreground] << ';'
              << ansiForeground[(int)background] + 10 << 'm'
              << s << std::flush;
}
