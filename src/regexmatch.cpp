// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#include "regexmatch.h"

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

#include <memory>
#include <vector>

namespace
{
    // small owners so every pcre2 object is freed, also on early returns
    struct CodeDeleter { void operator()(pcre2_code* c) const { pcre2_code_free(c); } };
    struct MatchDeleter { void operator()(pcre2_match_data* m) const { pcre2_match_data_free(m); } };
    using Code = std::unique_ptr<pcre2_code, CodeDeleter>;
    using MatchData = std::unique_ptr<pcre2_match_data, MatchDeleter>;

    std::string ErrorText(int code)
    {
        PCRE2_UCHAR buffer[256];
        pcre2_get_error_message(code, buffer, sizeof(buffer));
        return reinterpret_cast<char*>(buffer);
    }

    /// UTF-8 mode, but a body with broken UTF-8 still works (it is just not matched inside the broken part)
    Code Compile(const std::string& pattern, std::string& error)
    {
        int errorCode = 0;
        PCRE2_SIZE errorOffset = 0;
        pcre2_code* code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.c_str()), pattern.size(),
                                         PCRE2_UTF | PCRE2_MATCH_INVALID_UTF, &errorCode, &errorOffset, nullptr);
        if (!code)
        {
            error = "bad regex '" + pattern + "' at position " + std::to_string(errorOffset) + ": " + ErrorText(errorCode);
            return Code();
        }
        pcre2_jit_compile(code, PCRE2_JIT_COMPLETE); // faster when available, works fine without
        return Code(code);
    }

    /// > 0 match, PCRE2_ERROR_NOMATCH no match, other negative values are errors (match limit etc.)
    int Match(const Code& code, const MatchData& data, const std::string& text)
    {
        return pcre2_match(code.get(), reinterpret_cast<PCRE2_SPTR>(text.c_str()), text.size(), 0, 0, data.get(), nullptr);
    }
}

bool RegexSearch(const std::string& pattern, const std::string& text, bool& found, std::string& error)
{
    std::string value;
    return RegexCapture(pattern, text, value, found, error);
}

bool RegexCapture(const std::string& pattern, const std::string& text, std::string& value, bool& found, std::string& error)
{
    found = false;
    Code code = Compile(pattern, error);
    if (!code) return false;

    MatchData data(pcre2_match_data_create_from_pattern(code.get(), nullptr));
    int rc = Match(code, data, text);
    if (rc == PCRE2_ERROR_NOMATCH) return true;
    if (rc < 0)
    {
        error = "regex '" + pattern + "': " + ErrorText(rc);
        return false;
    }

    // group 1 when there is one and it took part in the match, otherwise the whole match
    PCRE2_SIZE* ovector = pcre2_get_ovector_pointer(data.get());
    uint32_t groups = 0;
    pcre2_pattern_info(code.get(), PCRE2_INFO_CAPTURECOUNT, &groups);
    int index = (groups >= 1 && rc > 1 && ovector[2] != PCRE2_UNSET) ? 1 : 0;
    value = text.substr(ovector[2 * index], ovector[2 * index + 1] - ovector[2 * index]);
    found = true;
    return true;
}

bool RegexReplace(const std::string& pattern, const std::string& text, const std::string& replacement,
                  std::string& result, std::string& error)
{
    Code code = Compile(pattern, error);
    if (!code) return false;

    // PCRE2_SUBSTITUTE_LITERAL: "*" or "$1" in the replacement are not special
    uint32_t options = PCRE2_SUBSTITUTE_GLOBAL | PCRE2_SUBSTITUTE_OVERFLOW_LENGTH | PCRE2_SUBSTITUTE_LITERAL;
    std::vector<PCRE2_UCHAR> buffer(text.size() + 256);
    for (int attempt = 0; attempt < 2; attempt++)
    {
        PCRE2_SIZE length = buffer.size();
        int rc = pcre2_substitute(code.get(), reinterpret_cast<PCRE2_SPTR>(text.c_str()), text.size(), 0, options,
                                  nullptr, nullptr, reinterpret_cast<PCRE2_SPTR>(replacement.c_str()), replacement.size(),
                                  buffer.data(), &length);
        if (rc >= 0)
        {
            result.assign(reinterpret_cast<char*>(buffer.data()), length);
            return true;
        }
        if (rc == PCRE2_ERROR_NOMEMORY)
        {
            buffer.resize(length + 1); // length now holds the size that is needed
            continue;
        }
        error = "regex '" + pattern + "': " + ErrorText(rc);
        return false;
    }
    error = "regex '" + pattern + "': result too large";
    return false;
}
