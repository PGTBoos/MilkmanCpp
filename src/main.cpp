// MilkManCpp - command line API test runner, C++ successor of the C# MilkMan.
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

// Reads queries.json (default: from the folder of the executable) and runs the tests in it.
//
//   milkman [queries file] [--server url] [--compare url] [--only pattern] [--html file] [--json file] [--junit file] [--verbose] [--stoponfail] [--nocolor]

#include "console.h"
#include "filters.h"
#include "httpclient.h"
#include "logentry.h"
#include "regexmatch.h"
#include "report.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <curl/curl.h>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

// exit codes: number of failed tests (max 254), 255 = could not run at all
static const int EXIT_FATAL = 255;

// ---- small helpers -------------------------------------------------------------------------

/// folder of the running executable (C#: Assembly.GetEntryAssembly().Location)
static fs::path ExecutableFolder()
{
#ifdef _WIN32
    wchar_t buffer[MAX_PATH * 4];
    DWORD len = GetModuleFileNameW(nullptr, buffer, (DWORD)(sizeof(buffer) / sizeof(buffer[0])));
    return fs::path(std::wstring(buffer, len)).parent_path();
#elif defined(__APPLE__)
    char buffer[4096];
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) == 0)
    {
        return fs::canonical(buffer).parent_path();
    }
    return fs::current_path();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::current_path() : p.parent_path();
#endif
}

/// current local time as yyyyMMdd-HHmmss, or another strftime format
static std::string NowStamp(const char* format = "%Y%m%d-%H%M%S")
{
    std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), format, &local);
    return buf;
}

static std::string ReplaceAll(std::string text, const std::string& from, const std::string& to)
{
    if (from.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos)
    {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

static std::string ToUpper(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}

static std::string ToLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

/// like Newtonsoft JToken.ToString(): strings without quotes, anything else as json text
static std::string JsonToString(const json& j)
{
    return j.is_string() ? j.get<std::string>() : j.dump();
}

static bool ReadFile(const fs::path& filename, std::string& content)
{
    std::ifstream in(filename, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    content = ss.str();
    return true;
}

// binary mode so "\n" stays "\n" on Windows too, same as the C# StreamWriter
static void FileWrite(const std::string& text, const fs::path& filename)
{
    std::ofstream file(filename, std::ios::binary | std::ios::trunc);
    file << text;
}

static std::string Join(const std::vector<std::string>& parts, const std::string& separator)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i > 0) out += separator;
        out += parts[i];
    }
    return out;
}

/// files made on Windows have \r\n, compare without them
static std::string NoCarriageReturns(std::string s)
{
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}

static void PrintHelp()
{
    std::cout <<
        "MilkManCpp " MILKMAN_VERSION " - console API tester\n"
        "Copyright (C) 2026 Peter Boos, free software under the GNU GPL v3 or later, no warranty\n\n"
        "usage: milkman [queries file] [options]\n\n"
        "  queries file      default: queries.json next to the executable\n"
        "  --server url      overrides config.server (run the same tests against another environment)\n"
        "  --only pattern    only run tests whose name matches, * and ? allowed, case insensitive\n"
        "  --compare url     run every test on a second server too and report the differences\n"
        "  --html file       also write an html report (one file, open it in a browser)\n"
        "  --json file       also write a json report (for scripts and other tools)\n"
        "  --junit file      also write a JUnit XML report (for Jenkins, Azure DevOps, GitLab)\n"
        "  --verbose         show every response body (same as config.verbose)\n"
        "  --stoponfail      stop at the first failing test\n"
        "  --nocolor         plain text output (automatic when output is redirected)\n"
        "  --help            this text\n\n"
        "exit code: failed tests + different answers (max 254), 255 when the tests could not run\n";
}

// ---- run state -----------------------------------------------------------------------------

struct Context
{
    std::string serverUrl;
    std::string apiVersion;
    std::string catalog;
    std::string testItem;
    std::string rundate;
    std::map<std::string, std::string> vars;   // config.variables + captured values
    HeaderList globalHeaders;
    std::vector<std::string> globalIgnores;    // config.ignore, for compare mode
    std::string defaultContentType = "text/xml; charset=utf-8";
    bool verbose = false;
    bool stopOnFail = false;
    int testdelay = 0;
};

/// one server to run the tests on. In compare mode there are two, each with its own captured values.
struct Environment
{
    Context c;
    std::unique_ptr<HttpClient> client;
};

struct Stats
{
    int passed = 0;
    int failed = 0;
    int skipped = 0;
    int same = 0;
    int different = 0;
};

/// "ignore" can be one expression or a list of them
static std::vector<std::string> ReadStringList(const json& value)
{
    std::vector<std::string> list;
    if (value.is_array())
    {
        for (const json& item : value) list.push_back(JsonToString(item));
    }
    else
    {
        list.push_back(JsonToString(value));
    }
    return list;
}

/// Rebuilds the queries replacing the .command macro text with variables
static std::string Rebuilder(const Context& c, std::string reformatRequest)
{
    reformatRequest = ReplaceAll(reformatRequest, ".serverurl.", c.serverUrl);
    reformatRequest = ReplaceAll(reformatRequest, ".apiversion.", c.apiVersion);
    reformatRequest = ReplaceAll(reformatRequest, ".catalog.", c.catalog);
    reformatRequest = ReplaceAll(reformatRequest, ".testitem.", c.testItem);
    reformatRequest = ReplaceAll(reformatRequest, ".rundate.", c.rundate);
    reformatRequest = ReplaceAll(reformatRequest, ".datenow.", NowStamp());
    for (const auto& v : c.vars)
    {
        reformatRequest = ReplaceAll(reformatRequest, "." + v.first + ".", v.second);
    }
    return reformatRequest;
}

/// {"name": "value", ...} as a header list, macros replaced in the values
static HeaderList ReadPairs(const Context& c, const json& object)
{
    HeaderList pairs;
    for (auto it = object.begin(); it != object.end(); ++it)
    {
        pairs.emplace_back(it.key(), Rebuilder(c, JsonToString(it.value())));
    }
    return pairs;
}

/// copy the test definition from json into the logentry. Throws json::exception on wrong types.
static void LoadTest(const json& subtest, const Context& c, logentry& logLine)
{
    logLine.testItem = c.testItem;
    if (subtest.contains("type")) { logLine.type = ToLower(JsonToString(subtest["type"])); }
    if (subtest.contains("url")) { logLine.url = Rebuilder(c, JsonToString(subtest["url"])); }
    if (subtest.contains("name")) { logLine.name = JsonToString(subtest["name"]); }
    if (subtest.contains("logscreen")) { logLine.logScreen = subtest["logscreen"].get<bool>(); }
    if (subtest.contains("expectedstatus")) { logLine.expectedStatus = subtest["expectedstatus"].get<int>(); }
    if (subtest.contains("bodyload")) { logLine.bodyLoad = Rebuilder(c, JsonToString(subtest["bodyload"])); }
    if (subtest.contains("body")) { logLine.bodyInline = Rebuilder(c, JsonToString(subtest["body"])); }
    if (subtest.contains("bodysave")) { logLine.bodySave = Rebuilder(c, JsonToString(subtest["bodysave"])); }
    if (subtest.contains("contenttype")) { logLine.contentType = JsonToString(subtest["contenttype"]); }
    if (subtest.contains("headers")) { logLine.headers = ReadPairs(c, subtest["headers"]); }
    if (subtest.contains("wait")) { logLine.wait = subtest["wait"].get<int>(); }
    if (subtest.contains("skip")) { logLine.skip = subtest["skip"].get<bool>(); }
    if (subtest.contains("stoponfail")) { logLine.stopOnFail = subtest["stoponfail"].get<bool>(); }

    if (subtest.contains("filtered")) { logLine.filtered = JsonToString(subtest["filtered"]); }
    if (subtest.contains("jsonfiltered")) { logLine.jsonFiltered = JsonToString(subtest["jsonfiltered"]); }
    if (subtest.contains("capture"))
    {
        // capture expressions are not macro replaced, regex dots would get eaten
        for (auto it = subtest["capture"].begin(); it != subtest["capture"].end(); ++it)
        {
            logLine.captures.emplace_back(it.key(), JsonToString(it.value()));
        }
    }

    if (subtest.contains("shouldbe")) { logLine.shouldBe = Rebuilder(c, JsonToString(subtest["shouldbe"])); }
    if (subtest.contains("contains")) { logLine.contains = Rebuilder(c, JsonToString(subtest["contains"])); }
    if (subtest.contains("regex")) { logLine.regex = JsonToString(subtest["regex"]); }
    if (subtest.contains("notempty")) { logLine.notEmpty = subtest["notempty"].get<bool>(); }
    if (subtest.contains("count")) { logLine.count = subtest["count"].get<int>(); }
    if (subtest.contains("comparefile")) { logLine.compareFile = Rebuilder(c, JsonToString(subtest["comparefile"])); }
    if (subtest.contains("maxms")) { logLine.maxMs = subtest["maxms"].get<int>(); }
    if (subtest.contains("headercontains")) { logLine.headerContains = ReadPairs(c, subtest["headercontains"]); }

    // compare mode, ignore expressions are not macro replaced (same reason as capture)
    if (subtest.contains("compare")) { logLine.compare = subtest["compare"].get<bool>(); }
    logLine.ignores = c.globalIgnores;
    if (subtest.contains("ignore"))
    {
        std::vector<std::string> own = ReadStringList(subtest["ignore"]);
        logLine.ignores.insert(logLine.ignores.end(), own.begin(), own.end());
    }
}

/// filters, captures and assertions on a response. Sets pass, statusCustom, body and failures.
static void Evaluate(logentry& logLine, const HttpResponse& response, Context& c)
{
    std::vector<std::string> errors;   // assertion problems, shown in statusCustom
    bool assertions = false;           // any check besides the http status asked for

    // The http status: expectedstatus when given (0 = do not care), otherwise any 2xx
    bool statusOk;
    if (response.statusCode == 0)
    {
        statusOk = false;
        logLine.failures.push_back("no response: " + response.reasonPhrase);
    }
    else if (logLine.expectedStatus)
    {
        statusOk = *logLine.expectedStatus == 0 || *logLine.expectedStatus == response.statusCode;
        if (!statusOk)
        {
            logLine.failures.push_back("expected status " + std::to_string(*logLine.expectedStatus) +
                                       " got " + std::to_string(response.statusCode));
        }
    }
    else
    {
        statusOk = response.IsSuccessStatusCode();
        if (!statusOk)
        {
            logLine.failures.push_back("expected status 2xx got " + std::to_string(response.statusCode));
        }
    }

    // Filters reduce the body to the interesting values, one per line
    logLine.rawBody = response.body;
    logLine.responseHeaders = response.headers;
    logLine.body = response.body;
    std::vector<std::string> results;
    bool filterUsed = false;
    std::string error;
    if (logLine.filtered != "")
    {
        if (FilterXml(response.body, logLine.filtered, results, error))
        {
            logLine.body = Join(results, "\n");
            filterUsed = true;
        }
        else
        {
            errors.push_back("filtered: " + error);
        }
    }
    else if (logLine.jsonFiltered)
    {
        if (FilterJson(response.body, *logLine.jsonFiltered, results, error))
        {
            logLine.body = Join(results, "\n");
            filterUsed = true;
        }
        else
        {
            errors.push_back("jsonfiltered: " + error);
        }
    }

    // Captures always work on the full response, they become .name. macros for the next tests
    for (const auto& capture : logLine.captures)
    {
        std::string value;
        if (Capture(capture.second, response, value, error))
        {
            c.vars[capture.first] = value;
        }
        else
        {
            errors.push_back("capture " + capture.first + ": " + error);
        }
    }

    // Assertions
    if (logLine.shouldBe)
    {
        assertions = true;
        if (*logLine.shouldBe != logLine.body)
        {
            errors.push_back("shouldbe, got: " + logLine.body);
        }
    }
    if (logLine.contains)
    {
        assertions = true;
        if (logLine.body.find(*logLine.contains) == std::string::npos)
        {
            errors.push_back("does not contain: " + *logLine.contains);
        }
    }
    if (logLine.regex)
    {
        assertions = true;
        bool found = false;
        std::string regexError;
        if (!RegexSearch(*logLine.regex, logLine.body, found, regexError))
        {
            errors.push_back(regexError);
        }
        else if (!found)
        {
            errors.push_back("regex no match: " + *logLine.regex);
        }
    }
    if (logLine.notEmpty)
    {
        assertions = true;
        if (logLine.body.empty())
        {
            errors.push_back("body is empty");
        }
    }
    if (logLine.count)
    {
        assertions = true;
        if (!filterUsed)
        {
            errors.push_back("count needs filtered or jsonfiltered");
        }
        else if ((int)results.size() != *logLine.count)
        {
            errors.push_back("count " + std::to_string(results.size()) + " expected " + std::to_string(*logLine.count));
        }
    }
    if (logLine.compareFile != "")
    {
        assertions = true;
        std::string expected;
        if (!ReadFile(logLine.compareFile, expected))
        {
            errors.push_back("can not read comparefile " + logLine.compareFile);
        }
        else if (NoCarriageReturns(expected) != NoCarriageReturns(logLine.body))
        {
            errors.push_back("differs from " + logLine.compareFile);
        }
    }
    if (logLine.maxMs)
    {
        assertions = true;
        if (response.ms > *logLine.maxMs)
        {
            errors.push_back("slow: " + std::to_string((int)response.ms) + " ms > " + std::to_string(*logLine.maxMs));
        }
    }
    for (const auto& h : logLine.headerContains)
    {
        assertions = true;
        std::string value = response.Header(h.first);
        if (ToLower(value).find(ToLower(h.second)) == std::string::npos)
        {
            errors.push_back("header " + h.first + " does not contain: " + h.second);
        }
    }

    logLine.pass = statusOk && errors.empty();
    if (!errors.empty())
    {
        logLine.statusCustom = "ERROR " + Join(errors, " | ");
        logLine.failures.insert(logLine.failures.end(), errors.begin(), errors.end());
    }
    else if (assertions)
    {
        logLine.statusCustom = "correct";
    }
}

/// Runs one test on one server: build the request, send it, check the answer.
/// No screen or log output here, so compare mode can run it twice and show both.
static logentry Execute(const json& subtest, Context& c, HttpClient& WebApi, const std::string& nameSuffix, bool mainServer)
{
    logentry logLine;
    logLine.resetWeb();

    try
    {
        LoadTest(subtest, c, logLine);
    }
    catch (const json::exception& e)
    {
        logLine.name += nameSuffix;
        logLine.statusCustom = std::string("ERROR test definition: ") + e.what();
        logLine.failures.push_back(logLine.statusCustom);
        return logLine;
    }
    logLine.name += nameSuffix;

    if (logLine.skip)
    {
        logLine.skipped = true;
        return logLine;
    }

    // Build the request
    HttpRequest request;
    request.method = ToUpper(logLine.type);
    request.url = logLine.url;
    std::string problem;

    static const char* methods[] = { "GET", "POST", "PUT", "PATCH", "DELETE", "HEAD" };
    if (std::find(std::begin(methods), std::end(methods), request.method) == std::end(methods))
    {
        problem = "ERROR unknown type '" + logLine.type + "', use get post put patch delete head";
    }

    if (problem.empty())
    {
        if (logLine.bodyInline)
        {
            request.hasBody = true;
            request.body = *logLine.bodyInline;
        }
        else if (logLine.bodyLoad != "")
        {
            if (ReadFile(logLine.bodyLoad, request.body))
            {
                request.hasBody = true;
                request.body = Rebuilder(c, request.body); // so captured .ids. can be used inside body files
            }
            else
            {
                problem = "ERROR can not read bodyload file " + logLine.bodyLoad;
            }
        }
        else if (request.method == "POST" || request.method == "PUT" || request.method == "PATCH")
        {
            problem = "ERROR " + logLine.type + " without body or bodyload was used";
        }
    }

    if (!problem.empty())
    {
        logLine.statusCustom = problem;
        logLine.failures.push_back(problem);
        return logLine;
    }

    // headers: global ones first, a test header with the same name replaces it
    request.headers = c.globalHeaders;
    for (const auto& h : logLine.headers)
    {
        auto same = std::find_if(request.headers.begin(), request.headers.end(),
                                 [&](const auto& g) { return EqualsNoCase(g.first, h.first); });
        if (same != request.headers.end()) same->second = h.second;
        else request.headers.push_back(h);
    }
    if (request.hasBody)
    {
        bool hasContentType = std::any_of(request.headers.begin(), request.headers.end(),
                                          [](const auto& h) { return EqualsNoCase(h.first, "Content-Type"); });
        if (!hasContentType)
        {
            request.headers.emplace_back("Content-Type", logLine.contentType != "" ? logLine.contentType : c.defaultContentType);
        }
    }

    // Send and check
    HttpResponse response = WebApi.Send(request);
    logLine.requestSent = true;
    logLine.requestHeaders = request.headers;
    logLine.requestBody = request.body;
    logLine.statusResult = response.statusCode;
    logLine.reasonPhrase = response.reasonPhrase;
    logLine.ms = response.ms;

    Evaluate(logLine, response, c);

    // in compare mode only the main server writes bodysave files, otherwise the second run overwrites them
    if (mainServer && logLine.bodySave != "" && response.statusCode != 0)
    {
        FileWrite(logLine.body, logLine.bodySave);
    }
    return logLine;
}

/// the text that is compared: formatted, ignores applied, filtered like the test asks
static std::string CompareBody(const logentry& e, std::string& error)
{
    std::string text = NormalizeForCompare(e.rawBody, e.ignores);
    std::vector<std::string> results;
    std::string filterError;
    if (e.filtered != "" && FilterXml(text, e.filtered, results, filterError))
    {
        text = Join(results, "\n");
    }
    else if (e.jsonFiltered && FilterJson(text, *e.jsonFiltered, results, filterError))
    {
        text = Join(results, "\n");
    }
    return ApplyRegexIgnores(text, e.ignores, error);
}

/// fills the compare fields of the main server entry
static void CompareRuns(logentry& a, const logentry& b)
{
    using State = logentry::CompareState;
    if (a.skipped)
    {
        a.compareState = State::None;
        return;
    }
    if (!a.compare)
    {
        a.compareState = State::NotCompared;
        a.compareDiffs.push_back("\"compare\": false");
        return;
    }
    if (!a.requestSent || !b.requestSent || a.statusResult == 0 || b.statusResult == 0)
    {
        a.compareState = State::NotCompared;
        a.compareDiffs.push_back("no answer from both servers");
        return;
    }

    if (a.statusResult != b.statusResult)
    {
        a.compareDiffs.push_back("status: - " + std::to_string(a.statusResult) + " " + a.reasonPhrase +
                                 "  + " + std::to_string(b.statusResult) + " " + b.reasonPhrase);
    }
    std::string error;
    std::string textA = CompareBody(a, error);
    std::string textB = CompareBody(b, error);
    if (!error.empty())
    {
        a.compareDiffs.push_back("ERROR " + error);
    }
    if (textA != textB)
    {
        std::vector<std::string> lines = LineDiff(textA, textB, 200);
        a.compareDiffs.insert(a.compareDiffs.end(), lines.begin(), lines.end());
    }
    a.compareState = a.compareDiffs.empty() ? State::Same : State::Different;
}

/// Runs one test on every server, shows and logs it. Returns false when the run should stop (stoponfail).
static bool RunTest(const json& subtest, std::vector<Environment>& envs, CsvLog& csv, RunReport& report,
                    Stats& stats, const std::string& nameSuffix)
{
    Context& main = envs[0].c;
    logentry a = Execute(subtest, main, *envs[0].client, nameSuffix, true);
    std::shared_ptr<logentry> b;
    if (envs.size() > 1)
    {
        b = std::make_shared<logentry>(Execute(subtest, envs[1].c, *envs[1].client, nameSuffix, false));
        CompareRuns(a, *b);
        b->compareState = a.compareState; // so the CSV row of the compare server shows it too
        a.other = b;
    }

    a.screenUpdate(main.verbose);
    if (b)
    {
        b->screenUpdate(main.verbose);
        a.screenCompare();
    }

    csv.Write(a, main.verbose || a.logScreen);
    if (b) csv.Write(*b, main.verbose || b->logScreen);
    report.Add(a);

    bool failed = false;
    for (const logentry* run : { &a, b.get() })
    {
        if (!run) continue;
        if (run->skipped) stats.skipped++;
        else if (run->pass) stats.passed++;
        else { stats.failed++; failed = true; }
    }
    if (a.compareState == logentry::CompareState::Same) stats.same++;
    if (a.compareState == logentry::CompareState::Different) stats.different++;

    if (a.skipped) return true;

    //Some delay one could easily overwhelm an API with too many requests with this code..
    std::this_thread::sleep_for(std::chrono::milliseconds(main.testdelay + a.wait));

    return !failed || !(a.stopOnFail || main.stopOnFail);
}

// ---- main ----------------------------------------------------------------------------------

int main(int argc, char* argv[])
{
    ConsoleInit();

    // command line
    fs::path queriesFile;
    std::string serverOverride, onlyPattern, junitArg, htmlArg, jsonArg, compareArg;
    bool verboseArg = false, stopOnFailArg = false;
    for (int i = 1; i < argc; i++)
    {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--help" || arg == "-h" || arg == "/?") { PrintHelp(); return 0; }
        else if (arg == "--server" && hasValue) { serverOverride = argv[++i]; }
        else if (arg == "--compare" && hasValue) { compareArg = argv[++i]; }
        else if (arg == "--only" && hasValue) { onlyPattern = argv[++i]; }
        else if (arg == "--junit" && hasValue) { junitArg = argv[++i]; }
        else if (arg == "--html" && hasValue) { htmlArg = argv[++i]; }
        else if (arg == "--json" && hasValue) { jsonArg = argv[++i]; }
        else if (arg == "--verbose") { verboseArg = true; }
        else if (arg == "--stoponfail") { stopOnFailArg = true; }
        else if (arg == "--nocolor") { ConsoleSetColor(false); }
        else if (arg.rfind("--", 0) != 0 && queriesFile.empty()) { queriesFile = fs::absolute(arg); }
        else
        {
            std::cout << "unknown or incomplete option: " << arg << "\n\n";
            PrintHelp();
            return EXIT_FATAL;
        }
    }

    //get local executable path to read the config file from
    if (queriesFile.empty())
    {
        queriesFile = ExecutableFolder() / "queries.json";
    }
    fs::path myLocation = queriesFile.parent_path(); // output and backups go next to the queries file

    json testfile;
    {
        std::string text;
        if (!ReadFile(queriesFile, text))
        {
            WriteColor("Can not read " + queriesFile.string() + "\n", ConsoleColor::White, ConsoleColor::DarkRed);
            ConsoleReset();
            return EXIT_FATAL;
        }
        testfile = json::parse(text, nullptr, false);
        if (testfile.is_discarded() || !testfile.is_object())
        {
            WriteColor(queriesFile.string() + " is not valid json\n", ConsoleColor::White, ConsoleColor::DarkRed);
            ConsoleReset();
            return EXIT_FATAL;
        }
    }

    //Macro .parameters below and help about below variables is on top of the test file, which serves as config/help file
    Context c;
    std::string user, pass, company, cafile, outputName, junitName, htmlName, jsonName;
    std::string compareServer, compareUser, comparePass, compareCompany;
    char csvSeparator = ',';
    bool insecure = false, showcomment = false, backmeup = false;
    try
    {
        const json config = testfile.value("config", json::object());
        c.serverUrl = config.value("server", "");
        user = config.value("user", "");
        pass = config.value("pass", "");
        c.catalog = config.value("catalog", "");
        company = config.value("company", "");
        c.verbose = config.value("verbose", false);
        c.apiVersion = config.value("apiversion", "");
        c.testItem = config.value("testitem", "");
        c.testdelay = config.value("testdelay", 0);
        c.stopOnFail = config.value("stoponfail", false);
        backmeup = config.value("backmeup", false);
        cafile = config.value("cafile", "");
        insecure = config.value("insecure", false);
        outputName = config.value("output", "output.rundate..csv");
        junitName = config.value("junit", "");
        htmlName = config.value("htmlreport", "");
        jsonName = config.value("jsonreport", "");
        std::string separator = config.value("csvseparator", ",");
        if (!separator.empty()) csvSeparator = separator[0];
        if (config.contains("contenttype")) c.defaultContentType = config["contenttype"].get<std::string>();
        if (config.contains("variables"))
        {
            for (auto it = config["variables"].begin(); it != config["variables"].end(); ++it)
            {
                c.vars[it.key()] = JsonToString(it.value());
            }
        }
        if (config.contains("ignore")) c.globalIgnores = ReadStringList(config["ignore"]);

        // second server for compare mode, login defaults to the same as the main server
        compareUser = user;
        comparePass = pass;
        compareCompany = company;
        if (config.contains("compare"))
        {
            const json& cmp = config["compare"];
            compareServer = cmp.value("server", "");
            compareUser = cmp.value("user", compareUser);
            comparePass = cmp.value("pass", comparePass);
            compareCompany = cmp.value("company", compareCompany);
        }
        showcomment = testfile.value("showcomment", false);
    }
    catch (const json::exception& e)
    {
        WriteColor(std::string("config error: ") + e.what() + "\n", ConsoleColor::White, ConsoleColor::DarkRed);
        ConsoleReset();
        return EXIT_FATAL;
    }

    if (!serverOverride.empty()) c.serverUrl = serverOverride;
    if (!compareArg.empty()) compareServer = compareArg;
    if (verboseArg) c.verbose = true;
    if (stopOnFailArg) c.stopOnFail = true;

    // backmeup is a safety feature, if people alter a config file before run, the original file is backed up, i recommend to set this to true
    if (backmeup)
    {
        //todo make config backups a bit smarter save only if a config has changed.
        std::string stem = queriesFile.stem().string();
        int i = 0;
        while (fs::exists(myLocation / (stem + "-backup" + std::to_string(i) + ".json")))
        {
            i++;
        }
        std::error_code ec;
        fs::copy_file(queriesFile, myLocation / (stem + "-backup" + std::to_string(i) + ".json"), ec);
    }

    // current run time of execution (this is not per api request)
    c.rundate = NowStamp();

    // global headers can use macros (variables from config)
    if (testfile.contains("config") && testfile["config"].contains("headers"))
    {
        c.globalHeaders = ReadPairs(c, testfile["config"]["headers"]);
    }

    fs::path output = myLocation / fs::path(Rebuilder(c, outputName)).filename();
    CsvLog csv(output, csvSeparator);
    RunReport report;
    Stats stats;

    RunInfo info;
    info.started = NowStamp("%Y-%m-%dT%H:%M:%S");
    info.server = c.serverUrl;
    info.compareServer = compareServer;
    info.testFile = queriesFile.filename().string();

    //Logon
    curl_global_init(CURL_GLOBAL_DEFAULT);
    {
        auto LoginName = [](const std::string& u, const std::string& comp)
        {
            return u.empty() ? "" : (comp.empty() ? u : comp + "\\" + u);
        };

        // one environment normally, two in compare mode. Each keeps its own captured values.
        std::vector<Environment> envs(1);
        envs[0].c = c;
        envs[0].client = std::make_unique<HttpClient>(LoginName(user, company), pass, cafile, insecure);
        if (!compareServer.empty())
        {
            envs.emplace_back();
            envs[1].c = c;
            envs[1].c.serverUrl = compareServer;
            envs[1].client = std::make_unique<HttpClient>(LoginName(compareUser, compareCompany), comparePass, cafile, insecure);
        }

        ConsoleClear();
        WriteColor("I'm your Milkman, started at " + c.rundate, ConsoleColor::Cyan);
        if (envs.size() > 1)
        {
            WriteColor("\nComparing " + envs[0].c.serverUrl + " (-) with " + envs[1].c.serverUrl + " (+)", ConsoleColor::Cyan);
        }

        if (showcomment && testfile.contains("comment"))
        {
            for (const json& line : testfile["comment"])
            {
                WriteColor("\n" + JsonToString(line), ConsoleColor::DarkGray);
            }
            std::cout << "\n\n";
        }

        //Parse tests
        const json tests = testfile.value("tests", json::array());
        bool keepGoing = true;
        for (const json& subtest : tests)
        {
            if (!keepGoing) break;

            // --only filters on the test name
            if (!onlyPattern.empty() && !WildcardMatch(onlyPattern, subtest.value("name", std::string())))
            {
                continue;
            }

            // testitem breaks the rule, it changes the 'global' .testitem. for this and all next tests
            if (subtest.contains("testitem"))
            {
                for (Environment& env : envs) env.c.testItem = JsonToString(subtest["testitem"]);
            }

            // foreach runs the same test for a list of test items, .testitem. is put back afterwards
            if (subtest.contains("foreach") && subtest["foreach"].is_array())
            {
                std::string savedItem = envs[0].c.testItem;
                for (const json& item : subtest["foreach"])
                {
                    for (Environment& env : envs) env.c.testItem = JsonToString(item);
                    keepGoing = RunTest(subtest, envs, csv, report, stats, " [" + JsonToString(item) + "]");
                    if (!keepGoing) break;
                }
                for (Environment& env : envs) env.c.testItem = savedItem;
            }
            else
            {
                keepGoing = RunTest(subtest, envs, csv, report, stats, "");
            }
        }

        if (!keepGoing)
        {
            WriteColor("\n\nStopped: stoponfail", ConsoleColor::White, ConsoleColor::DarkRed);
        }
    }
    curl_global_cleanup();

    info.passed = stats.passed;
    info.failed = stats.failed;
    info.skipped = stats.skipped;
    info.same = stats.same;
    info.different = stats.different;

    // reports: command line name wins, otherwise the config name (next to the queries file)
    auto ReportFile = [&](const std::string& arg, const std::string& configName)
    {
        if (!arg.empty()) return arg;
        if (configName.empty()) return std::string();
        return (myLocation / fs::path(Rebuilder(c, configName)).filename()).string();
    };
    std::string junitFile = ReportFile(junitArg, junitName);
    std::string htmlFile = ReportFile(htmlArg, htmlName);
    std::string jsonFile = ReportFile(jsonArg, jsonName);

    if (!junitFile.empty() && !report.SaveJUnit(fs::path(junitFile), info))
    {
        WriteColor("\nCan not write JUnit report " + junitFile, ConsoleColor::White, ConsoleColor::DarkRed);
    }
    if (!htmlFile.empty() && !report.SaveHtml(fs::path(htmlFile), info))
    {
        WriteColor("\nCan not write html report " + htmlFile, ConsoleColor::White, ConsoleColor::DarkRed);
    }
    if (!jsonFile.empty() && !report.SaveJson(fs::path(jsonFile), info))
    {
        WriteColor("\nCan not write json report " + jsonFile, ConsoleColor::White, ConsoleColor::DarkRed);
    }

    // summary
    WriteColor("\n\n" + std::to_string(stats.passed + stats.failed + stats.skipped) + " tests: ", ConsoleColor::Cyan);
    WriteColor(std::to_string(stats.passed) + " pass", ConsoleColor::Green);
    WriteColor(", ");
    WriteColor(std::to_string(stats.failed) + " fail", stats.failed > 0 ? ConsoleColor::Red : ConsoleColor::DarkGray);
    WriteColor(", " + std::to_string(stats.skipped) + " skipped");
    if (!compareServer.empty())
    {
        WriteColor("\nCompared: " + std::to_string(stats.same) + " same, ", ConsoleColor::Cyan);
        WriteColor(std::to_string(stats.different) + " different", stats.different > 0 ? ConsoleColor::Magenta : ConsoleColor::DarkGray);
    }
    WriteColor("\nLog: " + output.string());
    if (!junitFile.empty()) WriteColor("\nJUnit: " + junitFile);
    if (!htmlFile.empty()) WriteColor("\nHtml: " + htmlFile);
    if (!jsonFile.empty()) WriteColor("\nJson: " + jsonFile);

    WriteColor("\n\nMilkman ready, do you want some more milk?", ConsoleColor::Cyan);
    WriteColor("\n... ");
    ConsoleReset();
    std::cout << std::endl;

    return std::min(stats.failed + stats.different, 254);
}
