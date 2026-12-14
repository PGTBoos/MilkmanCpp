// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#pragma once
#include <string>
#include <utility>
#include <vector>

using HeaderList = std::vector<std::pair<std::string, std::string>>;

struct HttpRequest
{
    std::string method = "GET";   // GET POST PUT PATCH DELETE HEAD
    std::string url;
    HeaderList headers;
    bool hasBody = false;
    std::string body;
};

struct HttpResponse
{
    int statusCode = 0;        // 0 when no http answer at all (dns, connection refused, timeout)
    std::string reasonPhrase;  // "Not Found" etc, or the curl error text when statusCode is 0
    std::string body;
    HeaderList headers;        // response headers of the final answer (after redirects)
    double ms = 0;             // total time of the request in milliseconds

    bool IsSuccessStatusCode() const { return statusCode >= 200 && statusCode < 300; }

    /// value of a response header, name is case insensitive, "" when not there
    std::string Header(const std::string& name) const;
};

/// Small wrapper around libcurl, behaves like the .NET HttpClient used in the C# version:
/// basic auth sent on every request, redirects followed, 100 second timeout, connection reuse.
class HttpClient
{
public:
    /// user empty = no basic auth (use an "Authorization" header instead, for example a Bearer token)
    /// cafile empty = system certificates, insecure = do not check certificates (self signed test servers)
    HttpClient(const std::string& user, const std::string& pass, const std::string& cafile, bool insecure);
    ~HttpClient();
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    HttpResponse Send(const HttpRequest& request);

private:
    void* curl; // CURL*, kept as void* so curl.h is not needed by every file
};

/// case insensitive compare, used for header names
bool EqualsNoCase(const std::string& a, const std::string& b);
