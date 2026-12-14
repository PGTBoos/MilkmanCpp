// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#include "httpclient.h"
#include <curl/curl.h>
#include <cctype>
#include <chrono>
#include <cstdlib>

bool EqualsNoCase(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
    {
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    }
    return true;
}

std::string HttpResponse::Header(const std::string& name) const
{
    for (const auto& h : headers)
    {
        if (EqualsNoCase(h.first, name)) return h.second;
    }
    return "";
}

static std::string Trim(const std::string& s)
{
    size_t begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

static size_t WriteBody(char* data, size_t size, size_t count, void* userdata)
{
    static_cast<std::string*>(userdata)->append(data, size * count);
    return size * count;
}

// Called for every header line.
// A status line "HTTP/1.1 404 Not Found" starts a new answer (redirect or "100 Continue"),
// so the reason and header list start over, the last answer wins.
static size_t ReadHeader(char* data, size_t size, size_t count, void* userdata)
{
    HttpResponse& response = *static_cast<HttpResponse*>(userdata);
    std::string line(data, size * count);
    if (line.rfind("HTTP/", 0) == 0)
    {
        response.reasonPhrase.clear();
        response.headers.clear();
        size_t first = line.find(' ');
        size_t second = (first == std::string::npos) ? std::string::npos : line.find(' ', first + 1);
        if (second != std::string::npos)
        {
            response.reasonPhrase = Trim(line.substr(second + 1));
        }
    }
    else
    {
        size_t colon = line.find(':');
        if (colon != std::string::npos)
        {
            response.headers.emplace_back(Trim(line.substr(0, colon)), Trim(line.substr(colon + 1)));
        }
    }
    return size * count;
}

// HTTP/2 has no reason phrase on the wire, .NET then fills in the standard text, so do we
static std::string DefaultReason(int code)
{
    switch (code)
    {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 415: return "Unsupported Media Type";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        case 504: return "Gateway Timeout";
        default:  return "";
    }
}

HttpClient::HttpClient(const std::string& user, const std::string& pass, const std::string& cafile, bool insecure)
{
    curl = curl_easy_init();
    if (!curl)
    {
        std::abort();
    }
    if (!user.empty())
    {
        // username and password set separately, so a ':' in the password can not confuse curl
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH, (long)CURLAUTH_BASIC);
        curl_easy_setopt(curl, CURLOPT_USERNAME, user.c_str());
        curl_easy_setopt(curl, CURLOPT_PASSWORD, pass.c_str());
    }
    if (!cafile.empty())
    {
        curl_easy_setopt(curl, CURLOPT_CAINFO, cafile.c_str());
    }
    if (insecure)
    {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 50L);
    curl_easy_setopt(curl, CURLOPT_UNRESTRICTED_AUTH, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 100L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteBody);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, ReadHeader);
}

HttpClient::~HttpClient()
{
    curl_easy_cleanup(curl);
}

HttpResponse HttpClient::Send(const HttpRequest& request)
{
    HttpResponse result;

    // start every request as a plain GET, then change what is needed
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L); // also switches NOBODY (HEAD) off again

    if (request.method == "HEAD")
    {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    }
    else if (request.hasBody)
    {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)request.body.size());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.c_str());
        if (request.method != "POST")
        {
            curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
        }
    }
    else if (request.method != "GET")
    {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
    }

    // "Expect:" empty switches off curl's "100-continue" wait on larger bodies (.NET does not do that either)
    struct curl_slist* headers = curl_slist_append(nullptr, "Expect:");
    for (const auto& h : request.headers)
    {
        headers = curl_slist_append(headers, (h.first + ": " + h.second).c_str());
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &result.body);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &result);

    auto start = std::chrono::steady_clock::now();
    CURLcode rc = curl_easy_perform(curl);
    result.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
    curl_slist_free_all(headers);

    if (rc != CURLE_OK)
    {
        // the C# version would crash here with an HttpRequestException, we report it instead
        result.statusCode = 0;
        result.reasonPhrase = curl_easy_strerror(rc);
        return result;
    }

    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    result.statusCode = (int)code;
    if (result.reasonPhrase.empty())
    {
        result.reasonPhrase = DefaultReason(result.statusCode);
    }
    return result;
}
