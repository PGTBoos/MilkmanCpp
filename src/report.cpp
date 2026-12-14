// MilkManCpp - console API tester
// Copyright (C) 2026 Peter Boos
// SPDX-License-Identifier: GPL-3.0-or-later
// This program is free software under the GNU GPL version 3 or later, see LICENSE.
// It comes WITHOUT ANY WARRANTY.

#include "report.h"
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <pugixml.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

// ---- shared helpers ------------------------------------------------------------------------

static const size_t MAX_BODY = 100 * 1024; // bodies in reports are cut here

static std::string ResultText(const logentry& e)
{
    return e.skipped ? "skip" : (e.pass ? "pass" : "fail");
}

static std::string CapBody(const std::string& body)
{
    if (body.size() <= MAX_BODY) return body;
    return body.substr(0, MAX_BODY) + "\n... cut, " + std::to_string(body.size()) + " bytes in total";
}

/// tokens and cookies do not belong in a report that may be shared
static HeaderList MaskHeaders(const HeaderList& headers)
{
    HeaderList masked = headers;
    for (auto& h : masked)
    {
        if (EqualsNoCase(h.first, "Authorization") || EqualsNoCase(h.first, "Proxy-Authorization"))
        {
            size_t space = h.second.find(' ');
            h.second = (space == std::string::npos ? "" : h.second.substr(0, space + 1)) + "****";
        }
        else if (EqualsNoCase(h.first, "Cookie") || EqualsNoCase(h.first, "Set-Cookie"))
        {
            h.second = "****";
        }
    }
    return masked;
}

static std::string JoinFailures(const logentry& e)
{
    std::string message;
    for (const std::string& f : e.failures)
    {
        if (!message.empty()) message += " | ";
        message += f;
    }
    return message;
}

// ---- CSV -----------------------------------------------------------------------------------

CsvLog::CsvLog(const fs::path& filename_, char separator_)
    : filename(filename_), separator(separator_)
{
    std::error_code ec;
    if (!fs::exists(filename, ec) || fs::file_size(filename, ec) == 0)
    {
        std::ofstream file(filename, std::ios::binary | std::ios::app);
        const char* columns[] = { "result", "testitem", "name", "type", "url", "status", "reason",
                                  "expected", "ms", "custom", "compare", "body" };
        for (size_t i = 0; i < sizeof(columns) / sizeof(columns[0]); i++)
        {
            if (i > 0) file << separator;
            file << columns[i];
        }
        file << "\n";
    }
}

// every field in quotes, a quote inside becomes two quotes (standard CSV, Excel reads it)
std::string CsvLog::Quote(const std::string& field) const
{
    std::string out = "\"";
    for (char c : field)
    {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    return out + "\"";
}

void CsvLog::Write(const logentry& e, bool withBody)
{
    std::string result = e.skipped ? "Skip" : (e.pass ? "Pass" : "Fail");
    std::string expected = e.expectedStatus ? std::to_string(*e.expectedStatus) : "";
    std::string ms = e.skipped ? "" : std::to_string((int)(e.ms + 0.5));

    std::string fields[] = { result, e.testItem, e.name, e.type, e.url,
                             e.skipped ? "" : std::to_string(e.statusResult), e.reasonPhrase,
                             expected, ms, e.statusCustom, e.compareText(), withBody ? e.body : "" };

    // binary mode so "\n" stays "\n" on Windows too, same as the C# StreamWriter
    std::ofstream file(filename, std::ios::binary | std::ios::app);
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++)
    {
        if (i > 0) file << separator;
        file << Quote(fields[i]);
    }
    file << "\n";
}

// ---- JUnit ---------------------------------------------------------------------------------

static void AddTestCase(pugi::xml_node suite, const logentry& e, const std::string& name)
{
    pugi::xml_node test = suite.append_child("testcase");
    test.append_attribute("name") = name.c_str();
    test.append_attribute("classname") = ("milkman." + e.testItem).c_str();
    test.append_attribute("time") = e.ms / 1000.0;

    if (e.skipped)
    {
        test.append_child("skipped");
        return;
    }
    if (!e.pass)
    {
        pugi::xml_node failure = test.append_child("failure");
        failure.append_attribute("message") = JoinFailures(e).c_str();
        failure.text().set((e.type + " " + e.url + "\n" + std::to_string(e.statusResult) + " " + e.reasonPhrase).c_str());
    }
    if (!e.body.empty())
    {
        test.append_child("system-out").text().set(CapBody(e.body).c_str());
    }
}

bool RunReport::SaveJUnit(const fs::path& filename, const RunInfo& info) const
{
    // in compare mode every test gives three test cases: main server, compare server, same answer
    int tests = 0, failures = 0, skipped = 0;
    double totalMs = 0;
    for (const logentry& e : entries)
    {
        const logentry* runs[] = { &e, e.other.get() };
        for (const logentry* r : runs)
        {
            if (!r) continue;
            tests++;
            if (r->skipped) skipped++;
            else if (!r->pass) failures++;
            totalMs += r->ms;
        }
        if (e.compareState == logentry::CompareState::Same || e.compareState == logentry::CompareState::Different)
        {
            tests++;
            if (e.compareState == logentry::CompareState::Different) failures++;
        }
    }

    pugi::xml_document doc;
    pugi::xml_node decl = doc.append_child(pugi::node_declaration);
    decl.append_attribute("version") = "1.0";
    decl.append_attribute("encoding") = "UTF-8";

    pugi::xml_node suites = doc.append_child("testsuites");
    pugi::xml_node suite = suites.append_child("testsuite");
    suite.append_attribute("name") = "milkmancpp";
    suite.append_attribute("tests") = tests;
    suite.append_attribute("failures") = failures;
    suite.append_attribute("errors") = 0;
    suite.append_attribute("skipped") = skipped;
    suite.append_attribute("time") = totalMs / 1000.0;
    suite.append_attribute("timestamp") = info.started.c_str();

    for (const logentry& e : entries)
    {
        AddTestCase(suite, e, e.name);
        if (e.other)
        {
            AddTestCase(suite, *e.other, e.name + " [" + info.compareServer + "]");
        }
        if (e.compareState == logentry::CompareState::Same || e.compareState == logentry::CompareState::Different)
        {
            pugi::xml_node test = suite.append_child("testcase");
            test.append_attribute("name") = (e.name + " [same answer]").c_str();
            test.append_attribute("classname") = ("milkman." + e.testItem).c_str();
            test.append_attribute("time") = 0;
            if (e.compareState == logentry::CompareState::Different)
            {
                std::string diff;
                for (const std::string& d : e.compareDiffs) diff += d + "\n";
                pugi::xml_node failure = test.append_child("failure");
                failure.append_attribute("message") = "answers differ between the servers";
                failure.text().set(diff.c_str());
            }
        }
    }
    return doc.save_file(filename.c_str(), "  ");
}

// ---- JSON ----------------------------------------------------------------------------------

static json HeadersJson(const HeaderList& headers)
{
    json out = json::array();
    for (const auto& h : MaskHeaders(headers))
    {
        out.push_back({ { "name", h.first }, { "value", h.second } });
    }
    return out;
}

static json RunJson(const logentry& e)
{
    json run = {
        { "result", ResultText(e) },
        { "url", e.url },
        { "status", e.statusResult },
        { "reason", e.reasonPhrase },
        { "ms", (int)(e.ms + 0.5) },
        { "custom", e.statusCustom },
        { "failures", e.failures },
    };
    if (e.requestSent)
    {
        run["request"] = { { "method", e.type }, { "url", e.url }, { "headers", HeadersJson(e.requestHeaders) },
                           { "body", CapBody(e.requestBody) } };
        run["response"] = { { "status", e.statusResult }, { "headers", HeadersJson(e.responseHeaders) },
                            { "body", CapBody(e.rawBody) }, { "filtered", CapBody(e.body) } };
    }
    return run;
}

bool RunReport::SaveJson(const fs::path& filename, const RunInfo& info) const
{
    json report = {
        { "tool", "MilkManCpp" },
        { "version", MILKMAN_VERSION },
        { "started", info.started },
        { "testfile", info.testFile },
        { "server", info.server },
        { "summary", { { "tests", info.passed + info.failed + info.skipped }, { "pass", info.passed },
                       { "fail", info.failed }, { "skipped", info.skipped } } },
        { "tests", json::array() },
    };
    if (!info.compareServer.empty())
    {
        report["compareserver"] = info.compareServer;
        report["summary"]["same"] = info.same;
        report["summary"]["different"] = info.different;
    }

    for (const logentry& e : entries)
    {
        json test = RunJson(e);
        test["name"] = e.name;
        test["testitem"] = e.testItem;
        test["type"] = e.type;
        test["expected"] = e.expectedStatus ? json(*e.expectedStatus) : json(nullptr);
        if (e.other)
        {
            test["compare"] = { { "result", e.compareText() }, { "differences", e.compareDiffs },
                                { "server", RunJson(*e.other) } };
        }
        report["tests"].push_back(test);
    }

    std::ofstream file(filename, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    // replace: a cut body can end in the middle of a utf-8 character
    file << report.dump(2, ' ', false, json::error_handler_t::replace) << "\n";
    return (bool)file;
}

// ---- HTML ----------------------------------------------------------------------------------

static std::string Html(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text)
    {
        switch (c)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c;
        }
    }
    return out;
}

static std::string Lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::string HeadersHtml(const HeaderList& headers)
{
    if (headers.empty()) return "<p class=\"none\">no headers</p>";
    std::string out = "<table class=\"headers\">";
    for (const auto& h : MaskHeaders(headers))
    {
        out += "<tr><th>" + Html(h.first) + "</th><td>" + Html(h.second) + "</td></tr>";
    }
    return out + "</table>";
}

static std::string BodyHtml(const std::string& body)
{
    if (body.empty()) return "<p class=\"none\">empty</p>";
    return "<pre>" + Html(CapBody(body)) + "</pre>";
}

/// request + response of one server
static std::string RunHtml(const logentry& e, const std::string& title)
{
    std::string out = "<div class=\"run\"><h3>" + Html(title) + "</h3>";
    if (!e.failures.empty())
    {
        out += "<ul class=\"problems\">";
        for (const std::string& f : e.failures) out += "<li>" + Html(f) + "</li>";
        out += "</ul>";
    }
    if (!e.requestSent)
    {
        return out + "<p class=\"none\">no request was sent</p></div>";
    }
    out += "<h4>Request</h4><p class=\"line\">" + Html(e.type) + " " + Html(e.url) + "</p>";
    out += HeadersHtml(e.requestHeaders);
    if (!e.requestBody.empty()) out += BodyHtml(e.requestBody);

    out += "<h4>Response</h4><p class=\"line\">" + std::to_string(e.statusResult) + " " + Html(e.reasonPhrase) +
           " &middot; " + std::to_string((int)(e.ms + 0.5)) + " ms</p>";
    out += HeadersHtml(e.responseHeaders);
    out += BodyHtml(e.rawBody);
    if (e.body != e.rawBody)
    {
        out += "<h4>Filtered</h4>" + BodyHtml(e.body);
    }
    return out + "</div>";
}

static const char* HTML_STYLE = R"CSS(
:root { --bg:#f6f7f9; --card:#fff; --text:#1d2330; --muted:#6b7280; --line:#e3e6eb;
        --pass:#1a7f37; --fail:#c62828; --skip:#8a8f98; --diff:#8e24aa; --same:#00838f; --code:#f1f3f5; }
@media (prefers-color-scheme: dark) {
  :root { --bg:#14161a; --card:#1d2026; --text:#e6e8eb; --muted:#9aa1ab; --line:#2c3038;
          --pass:#3fb950; --fail:#f05454; --skip:#8a8f98; --diff:#d17be6; --same:#26c6da; --code:#15171b; }
}
* { box-sizing:border-box; }
body { margin:0; font:14px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; background:var(--bg); color:var(--text); }
header { padding:24px 32px 8px; }
h1 { margin:0 0 4px; font-size:22px; }
.sub { color:var(--muted); }
.cards { display:flex; gap:12px; flex-wrap:wrap; margin:16px 0; }
.card { background:var(--card); border:1px solid var(--line); border-radius:8px; padding:10px 16px; min-width:96px; }
.card b { display:block; font-size:22px; }
.card span { color:var(--muted); font-size:12px; text-transform:uppercase; letter-spacing:.04em; }
.card.pass b { color:var(--pass); } .card.fail b { color:var(--fail); } .card.skip b { color:var(--skip); }
.card.same b { color:var(--same); } .card.different b { color:var(--diff); }
.bar { display:flex; gap:8px; flex-wrap:wrap; align-items:center; margin:8px 0 0; }
.bar button { background:var(--card); color:var(--text); border:1px solid var(--line); border-radius:6px; padding:5px 12px; cursor:pointer; font:inherit; }
.bar button.on { border-color:var(--text); font-weight:600; }
.bar input { margin-left:auto; padding:5px 10px; border:1px solid var(--line); border-radius:6px; background:var(--card); color:var(--text); font:inherit; min-width:220px; }
main { padding:8px 32px 40px; }
details { background:var(--card); border:1px solid var(--line); border-radius:8px; margin:6px 0; }
summary { list-style:none; cursor:pointer; padding:9px 14px; display:flex; gap:10px; align-items:baseline; flex-wrap:wrap; }
summary::-webkit-details-marker { display:none; }
.badge { font-size:11px; font-weight:700; text-transform:uppercase; padding:2px 8px; border-radius:4px; color:#fff; min-width:44px; text-align:center; }
.badge.pass { background:var(--pass); } .badge.fail { background:var(--fail); } .badge.skip { background:var(--skip); }
.badge.same { background:var(--same); } .badge.different { background:var(--diff); } .badge.notcompared { background:var(--skip); }
.name { font-weight:600; }
.meta { color:var(--muted); font-family:ui-monospace,Consolas,monospace; font-size:12px; overflow-wrap:anywhere; }
.custom { color:var(--muted); }
.custom.err { color:var(--fail); }
.detail { padding:4px 14px 14px; border-top:1px solid var(--line); }
.runs { display:grid; grid-template-columns:repeat(auto-fit,minmax(380px,1fr)); gap:16px; }
.run { min-width:0; }
h3 { font-size:14px; margin:12px 0 4px; } h4 { font-size:12px; margin:10px 0 4px; color:var(--muted); text-transform:uppercase; letter-spacing:.04em; }
.line { font-family:ui-monospace,Consolas,monospace; font-size:12px; margin:2px 0; overflow-wrap:anywhere; }
pre { background:var(--code); border:1px solid var(--line); border-radius:6px; padding:8px 10px; margin:4px 0; max-height:420px; overflow:auto; font-size:12px; white-space:pre-wrap; overflow-wrap:anywhere; }
table.headers { border-collapse:collapse; font-size:12px; font-family:ui-monospace,Consolas,monospace; }
table.headers th { text-align:left; padding:1px 12px 1px 0; color:var(--muted); font-weight:500; vertical-align:top; white-space:nowrap; }
table.headers td { padding:1px 0; overflow-wrap:anywhere; }
.problems { color:var(--fail); margin:6px 0; padding-left:18px; }
.none { color:var(--muted); font-style:italic; margin:2px 0; }
.diff .del { color:var(--fail); } .diff .add { color:var(--pass); }
.hidden { display:none; }
footer { color:var(--muted); padding:0 32px 32px; font-size:12px; }
)CSS";

static const char* HTML_SCRIPT = R"JS(
var filter = "all";
function apply() {
  var text = document.getElementById("search").value.toLowerCase();
  document.querySelectorAll("details.test").forEach(function (d) {
    var show = filter === "all" || d.dataset.result === filter || d.dataset.compare === filter;
    if (text && d.dataset.name.indexOf(text) < 0) show = false;
    d.classList.toggle("hidden", !show);
  });
}
document.querySelectorAll(".bar button").forEach(function (b) {
  b.addEventListener("click", function () {
    document.querySelectorAll(".bar button").forEach(function (x) { x.classList.remove("on"); });
    b.classList.add("on");
    filter = b.dataset.filter;
    apply();
  });
});
document.getElementById("search").addEventListener("input", apply);
)JS";

bool RunReport::SaveHtml(const fs::path& filename, const RunInfo& info) const
{
    bool comparing = !info.compareServer.empty();
    int total = info.passed + info.failed + info.skipped;

    std::string out;
    out += "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
           "<title>MilkManCpp report " + Html(info.started) + "</title><style>" + HTML_STYLE + "</style></head><body>\n";

    // header and summary
    out += "<header><h1>MilkManCpp report</h1><div class=\"sub\">" + Html(info.started) + " &middot; " +
           Html(info.testFile) + " &middot; " + Html(info.server);
    if (comparing) out += " compared with " + Html(info.compareServer);
    out += "</div><div class=\"cards\">";
    out += "<div class=\"card\"><b>" + std::to_string(total) + "</b><span>tests</span></div>";
    out += "<div class=\"card pass\"><b>" + std::to_string(info.passed) + "</b><span>pass</span></div>";
    out += "<div class=\"card fail\"><b>" + std::to_string(info.failed) + "</b><span>fail</span></div>";
    out += "<div class=\"card skip\"><b>" + std::to_string(info.skipped) + "</b><span>skipped</span></div>";
    if (comparing)
    {
        out += "<div class=\"card same\"><b>" + std::to_string(info.same) + "</b><span>same</span></div>";
        out += "<div class=\"card different\"><b>" + std::to_string(info.different) + "</b><span>different</span></div>";
    }
    out += "</div><div class=\"bar\">"
           "<button class=\"on\" data-filter=\"all\">All</button>"
           "<button data-filter=\"fail\">Fail</button>"
           "<button data-filter=\"pass\">Pass</button>"
           "<button data-filter=\"skip\">Skipped</button>";
    if (comparing) out += "<button data-filter=\"different\">Different</button>";
    out += "<input id=\"search\" type=\"search\" placeholder=\"Search test names\"></div></header>\n<main>\n";

    // one block per test, click to open
    for (const logentry& e : entries)
    {
        std::string result = ResultText(e);
        std::string compare = e.compareText();
        std::string compareClass = compare == "not compared" ? "notcompared" : compare;

        out += "<details class=\"test\" data-result=\"" + result + "\" data-compare=\"" + compareClass +
               "\" data-name=\"" + Html(Lower(e.name)) + "\"><summary>";
        out += "<span class=\"badge " + result + "\">" + result + "</span>";
        if (comparing && !compare.empty())
        {
            out += "<span class=\"badge " + compareClass + "\">" + Html(compare) + "</span>";
        }
        out += "<span class=\"name\">" + Html(e.name) + "</span>";
        if (!e.skipped)
        {
            out += "<span class=\"meta\">" + Html(e.type) + " " + Html(e.url) + " &middot; " +
                   std::to_string(e.statusResult) + " " + Html(e.reasonPhrase) + " &middot; " +
                   std::to_string((int)(e.ms + 0.5)) + " ms</span>";
        }
        if (!e.statusCustom.empty())
        {
            bool error = e.statusCustom.rfind("ERROR", 0) == 0;
            out += "<span class=\"custom" + std::string(error ? " err" : "") + "\">" + Html(e.statusCustom) + "</span>";
        }
        out += "</summary><div class=\"detail\">";

        if (e.skipped)
        {
            out += "<p class=\"none\">skipped</p>";
        }
        else
        {
            if (e.compareState == logentry::CompareState::Different)
            {
                out += "<h3>Differences</h3><pre class=\"diff\">";
                for (const std::string& d : e.compareDiffs)
                {
                    std::string cls = d.rfind("- ", 0) == 0 ? "del" : (d.rfind("+ ", 0) == 0 ? "add" : "");
                    out += cls.empty() ? Html(d) + "\n" : "<span class=\"" + cls + "\">" + Html(d) + "</span>\n";
                }
                out += "</pre>";
            }
            out += "<div class=\"runs\">";
            out += RunHtml(e, comparing ? "- " + info.server : info.server);
            if (e.other) out += RunHtml(*e.other, "+ " + info.compareServer);
            out += "</div>";
        }
        out += "</div></details>\n";
    }

    out += "</main><footer>MilkManCpp " MILKMAN_VERSION " &middot; Authorization and cookie values are masked, "
           "bodies are cut at 100 KB.</footer>\n<script>" + std::string(HTML_SCRIPT) + "</script></body></html>\n";

    std::ofstream file(filename, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << out;
    return (bool)file;
}
