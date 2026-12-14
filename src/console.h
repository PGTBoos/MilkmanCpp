// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include <string>

// Same names and order as .NET System.ConsoleColor, so the port reads the same as the C# version
enum class ConsoleColor
{
    Black, DarkBlue, DarkGreen, DarkCyan, DarkRed, DarkMagenta, DarkYellow, Gray,
    DarkGray, Blue, Green, Cyan, Red, Magenta, Yellow, White
};

/// Prepare the console: on Windows enable ANSI colors + UTF-8 and enlarge the window/buffer.
/// On Unix terminals ANSI colors just work, so there is little to do.
void ConsoleInit();

/// Colors on or off. Off by default when output goes to a file or pipe (build server logs).
void ConsoleSetColor(bool on);

/// Clear screen and put the cursor top left
void ConsoleClear();

/// Back to the terminal default colors (call before exit, so the prompt is not colored)
void ConsoleReset();

/// colored console output
void WriteColor(const std::string& s,
                ConsoleColor foreground = ConsoleColor::DarkGray,
                ConsoleColor background = ConsoleColor::Black);
