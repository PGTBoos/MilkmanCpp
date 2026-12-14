// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include <string>

// Regular expressions through PCRE2 (Perl compatible, the library PHP and Git use).
// std::regex was used before, but it recurses per character and crashed on bodies of ~100 KB.
//
// Inline options at the start of a pattern:
//   (?i)  case insensitive
//   (?m)  ^ and $ match at every line instead of only the start and end of the body
//   (?s)  . also matches a newline
//
// All functions return false and fill error when the pattern is invalid.

/// does the pattern match somewhere in text
bool RegexSearch(const std::string& pattern, const std::string& text, bool& found, std::string& error);

/// first match: group 1 when the pattern has a group, otherwise the whole match. found = false when no match.
bool RegexCapture(const std::string& pattern, const std::string& text, std::string& value, bool& found, std::string& error);

/// every match replaced by replacement (taken literally)
bool RegexReplace(const std::string& pattern, const std::string& text, const std::string& replacement,
                  std::string& result, std::string& error);
