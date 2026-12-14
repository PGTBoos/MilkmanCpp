// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include "httpclient.h"
#include <string>
#include <vector>

// All functions return false + error text when the body can not be read (not xml / not json / bad expression).
// "Nothing found" is not an error, it gives an empty results list.

/// all nodes matching an XPath, as text (element InnerText or attribute value)
bool XPathSelect(const std::string& body, const std::string& xpath, std::vector<std::string>& results, std::string& error);

/// the "filtered" option: every <value code="..."> node
bool FilterXml(const std::string& body, const std::string& code, std::vector<std::string>& results, std::string& error);

/// the "jsonfiltered" option: JSON pointer like /data/0/name, an array gives one result per element
bool FilterJson(const std::string& body, const std::string& pointer, std::vector<std::string>& results, std::string& error);

/// the "capture" option, expression forms:
///   //xpath or xpath://xpath    first XPath match
///   json:/pointer              first JSON pointer match
///   header:Location            response header
///   regex:id=(\d+)             first group, or whole match when there is no group
bool Capture(const std::string& expression, const HttpResponse& response, std::string& value, std::string& error);

// ---- compare mode ----

/// Makes a body comparable between two servers:
/// xml and json are parsed and pretty printed, so layout and whitespace do not count,
/// then the parts matched by ignore expressions are replaced by "*":
///   //xpath or xpath://xpath    xml elements or attributes
///   json:/data/*/modified      json pointer, * matches every array element or object member
/// regex: ignores are not done here, see ApplyRegexIgnores (they run after filtering).
std::string NormalizeForCompare(const std::string& body, const std::vector<std::string>& ignores);

/// replaces every match of the regex: ignores by "*"
std::string ApplyRegexIgnores(const std::string& text, const std::vector<std::string>& ignores, std::string& error);

/// readable line differences, "- 12: text" from the main server, "+ 12: text" from the compare server
std::vector<std::string> LineDiff(const std::string& a, const std::string& b, size_t maxLines);

/// '*' and '?' wildcards, case insensitive (for --only)
bool WildcardMatch(const std::string& pattern, const std::string& text);
