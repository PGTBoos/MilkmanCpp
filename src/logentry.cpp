// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#include "logentry.h"
#include "console.h"
#include <algorithm>
#include <cctype>

static std::string ToUpper(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}

void logentry::screenUpdate(bool verbose) const
{
    if (skipped)
    {
        WriteColor("\n Skip ", ConsoleColor::Black, ConsoleColor::Gray);
        WriteColor(" " + name);
        return;
    }

    if (pass)
    {
        WriteColor("\n Pass ", ConsoleColor::White, ConsoleColor::DarkGreen);
        WriteColor(" ");
    }
    else
    {
        WriteColor("\n Fail ", ConsoleColor::Black, ConsoleColor::DarkRed);
        WriteColor(" ");
    }

    std::string expected = expectedStatus ? std::to_string(*expectedStatus) : "";
    std::string time = "(" + std::to_string((int)(ms + 0.5)) + " ms) ";

    //colors based upon results and http status
    ConsoleColor statusColor = ConsoleColor::DarkYellow; // < 200 (also 0 = no answer at all), 3xx and >= 600
    ConsoleColor urlColor = ConsoleColor::DarkYellow;
    if (200 <= statusResult && statusResult < 300) //succes
    {
        statusColor = ConsoleColor::Green;
        urlColor = ConsoleColor::Blue;
    }
    else if (400 <= statusResult && statusResult < 600) // some normal error
    {
        statusColor = ConsoleColor::DarkRed;
        urlColor = ConsoleColor::DarkRed;
    }

    WriteColor(std::to_string(statusResult) + " " + reasonPhrase + " ", statusColor);
    WriteColor(name + ":[" + expected + "] ");
    WriteColor(ToUpper(type) + ":" + url + " ", urlColor);
    WriteColor(time);

    if (statusCustom != "")
    {
        if (ToUpper(statusCustom).rfind("ERROR ", 0) == 0)
        {
            WriteColor(statusCustom, ConsoleColor::White, ConsoleColor::DarkRed);
        }
        else
        {
            WriteColor(statusCustom, ConsoleColor::Black, ConsoleColor::Blue);
        }
    }

    if (verbose || logScreen)
    {
        if (filtered != "" || jsonFiltered)
        {
            WriteColor("\n" + body, ConsoleColor::DarkMagenta);
        }
        else
        {
            WriteColor("\n" + body, ConsoleColor::DarkYellow);
        }
    }
}

std::string logentry::compareText() const
{
    switch (compareState)
    {
        case CompareState::Same:        return "same";
        case CompareState::Different:   return "different";
        case CompareState::NotCompared: return "not compared";
        default:                        return "";
    }
}

void logentry::screenCompare() const
{
    switch (compareState)
    {
        case CompareState::Same:
            WriteColor("\n Same ", ConsoleColor::Black, ConsoleColor::DarkCyan);
            WriteColor(" both servers answer the same");
            break;
        case CompareState::NotCompared:
            WriteColor("\n  --  ", ConsoleColor::Black, ConsoleColor::Gray);
            WriteColor(compareDiffs.empty() ? " not compared" : " not compared: " + compareDiffs[0]);
            break;
        case CompareState::Different:
        {
            WriteColor("\n Diff ", ConsoleColor::White, ConsoleColor::DarkMagenta);
            // show a few lines, the reports have them all
            const size_t maxLines = 6;
            for (size_t i = 0; i < compareDiffs.size() && i < maxLines; i++)
            {
                WriteColor((i == 0 ? " " : "\n       ") + compareDiffs[i], ConsoleColor::Magenta);
            }
            if (compareDiffs.size() > maxLines)
            {
                WriteColor("\n       ... " + std::to_string(compareDiffs.size() - maxLines) + " more, see the html report");
            }
            break;
        }
        default:
            break;
    }
}

void logentry::resetWeb()
{
    *this = logentry();
}
