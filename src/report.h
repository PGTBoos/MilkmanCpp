// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include "logentry.h"
#include <filesystem>
#include <string>
#include <vector>

#define MILKMAN_VERSION "2.0"

/// CSV log, one row per test, all fields quoted so commas / newlines in a body do not break the columns.
/// The header row is written when the file is new.
class CsvLog
{
public:
    CsvLog(const std::filesystem::path& filename, char separator);
    void Write(const logentry& entry, bool withBody);

private:
    std::string Quote(const std::string& field) const;
    std::filesystem::path filename;
    char separator;
};

/// what the reports say about the run as a whole
struct RunInfo
{
    std::string started;          // 2026-12-14T21:03:18
    std::string server;
    std::string compareServer;    // "" when not comparing
    std::string testFile;
    int passed = 0;
    int failed = 0;
    int skipped = 0;
    int same = 0;
    int different = 0;
};

/// Collects every test of the run and writes the JUnit, HTML and JSON reports at the end.
/// Secrets in Authorization and Cookie headers are masked, bodies are cut at 100 KB.
class RunReport
{
public:
    void Add(const logentry& entry) { entries.push_back(entry); }
    bool SaveJUnit(const std::filesystem::path& filename, const RunInfo& info) const;
    bool SaveHtml(const std::filesystem::path& filename, const RunInfo& info) const;
    bool SaveJson(const std::filesystem::path& filename, const RunInfo& info) const;

private:
    std::vector<logentry> entries;
};
