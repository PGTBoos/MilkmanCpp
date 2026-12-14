// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include "httpclient.h"
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// One test line: what was asked in queries.json and what came back.
// The C# "string?" fields are plain strings here, empty means "not set".
// Fields where "" or 0 is a valid value use std::optional to keep a real "not set" state.
class logentry
{
public:
    // ---- what the test asks (from queries.json) ----
    std::string testItem;
    std::string url;
    std::string type;
    std::string name;
    bool logScreen = false;
    std::optional<int> expectedStatus;
    std::string bodyLoad;
    std::optional<std::string> bodyInline;  // "body": request body written in the test itself
    std::string bodySave;
    std::string contentType;                // "" = text/xml; charset=utf-8
    HeaderList headers;                     // request headers of this test
    int wait = 0;
    bool skip = false;
    bool stopOnFail = false;

    // filters
    std::string filtered;                   // xml <value code="...">
    std::optional<std::string> jsonFiltered;// JSON pointer, "" is the whole document
    HeaderList captures;                    // variable name, expression

    // assertions
    std::optional<std::string> shouldBe;
    std::optional<std::string> contains;
    std::optional<std::string> regex;
    bool notEmpty = false;
    std::optional<int> count;
    std::string compareFile;
    std::optional<int> maxMs;
    HeaderList headerContains;              // header name, text it must contain

    // compare mode
    bool compare = true;                    // "compare": false leaves this test out of the comparison
    std::vector<std::string> ignores;       // config + test "ignore": parts that may differ between servers

    // ---- what was sent (for the html / json reports) ----
    bool requestSent = false;
    HeaderList requestHeaders;
    std::string requestBody;

    // ---- what came back ----
    HeaderList responseHeaders;
    std::string rawBody;                    // response body before filtering
    bool pass = false;
    bool skipped = false;
    int statusResult = 0;
    std::string reasonPhrase;
    std::string statusCustom;               // to give custom states besides html status, higher application logic.
    std::string body;
    double ms = 0;
    std::vector<std::string> failures;      // every reason this test failed (for the JUnit report)

    // ---- compare result, only filled in compare mode, on the entry of the main server ----
    enum class CompareState { None, Same, Different, NotCompared };
    CompareState compareState = CompareState::None;
    std::vector<std::string> compareDiffs;  // readable differences, status first, then body lines
    std::shared_ptr<logentry> other;        // the same test on the compare server

    // screen update is the improved version of console color output
    void screenUpdate(bool verbose) const;

    /// the compare outcome on screen, below the two test lines
    void screenCompare() const;

    /// "same", "different", "not compared" or ""
    std::string compareText() const;

    void resetWeb();
};
