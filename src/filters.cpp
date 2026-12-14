#include "filters.h"
#include <cctype>
#include <regex>
#include <nlohmann/json.hpp>
#include <pugixml.hpp>

using json = nlohmann::json;

/// XmlNode.InnerText: all text below a node glued together
static void InnerText(const pugi::xml_node& node, std::string& out)
{
    for (pugi::xml_node child : node.children())
    {
        if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata)
        {
            out += child.value();
        }
        else
        {
            InnerText(child, out);
        }
    }
}

bool XPathSelect(const std::string& body, const std::string& xpath, std::vector<std::string>& results, std::string& error)
{
    results.clear();
    pugi::xml_document xdoc;
    pugi::xml_parse_result parsed = xdoc.load_string(body.c_str());
    if (!parsed)
    {
        error = std::string("response is not xml: ") + parsed.description();
        return false;
    }
    try
    {
        for (const pugi::xpath_node& found : xdoc.select_nodes(xpath.c_str()))
        {
            if (found.attribute())
            {
                results.push_back(found.attribute().value());
            }
            else
            {
                std::string text;
                InnerText(found.node(), text);
                results.push_back(text);
            }
        }
    }
    catch (const pugi::xpath_exception& e)
    {
        error = std::string("bad xpath: ") + e.what();
        return false;
    }
    return true;
}

bool FilterXml(const std::string& body, const std::string& code, std::vector<std::string>& results, std::string& error)
{
    return XPathSelect(body, "//value[@code='" + code + "']", results, error);
}

// strings without quotes, anything else as json text
static std::string JsonText(const json& j)
{
    return j.is_string() ? j.get<std::string>() : j.dump();
}

bool FilterJson(const std::string& body, const std::string& pointer, std::vector<std::string>& results, std::string& error)
{
    results.clear();
    json doc = json::parse(body, nullptr, false);
    if (doc.is_discarded())
    {
        error = "response is not json";
        return false;
    }
    try
    {
        json::json_pointer ptr(pointer);
        if (!doc.contains(ptr))
        {
            return true; // nothing found
        }
        const json& found = doc.at(ptr);
        if (found.is_array())
        {
            for (const json& element : found)
            {
                results.push_back(JsonText(element));
            }
        }
        else
        {
            results.push_back(JsonText(found));
        }
    }
    catch (const json::exception& e)
    {
        error = std::string("bad json pointer: ") + e.what();
        return false;
    }
    return true;
}

static bool StartsWith(const std::string& s, const std::string& prefix)
{
    return s.rfind(prefix, 0) == 0;
}

bool Capture(const std::string& expression, const HttpResponse& response, std::string& value, std::string& error)
{
    std::vector<std::string> results;

    if (StartsWith(expression, "header:"))
    {
        value = response.Header(expression.substr(7));
        if (value.empty())
        {
            error = "header not found";
            return false;
        }
        return true;
    }

    if (StartsWith(expression, "regex:"))
    {
        try
        {
            std::smatch match;
            if (!std::regex_search(response.body, match, std::regex(expression.substr(6))))
            {
                error = "regex no match";
                return false;
            }
            value = match.size() > 1 ? match[1].str() : match[0].str();
            return true;
        }
        catch (const std::regex_error& e)
        {
            error = std::string("bad regex: ") + e.what();
            return false;
        }
    }

    bool ok;
    if (StartsWith(expression, "json:"))
    {
        ok = FilterJson(response.body, expression.substr(5), results, error);
    }
    else if (StartsWith(expression, "xpath:"))
    {
        ok = XPathSelect(response.body, expression.substr(6), results, error);
    }
    else
    {
        ok = XPathSelect(response.body, expression, results, error);
    }
    if (!ok) return false;
    if (results.empty())
    {
        error = "not found";
        return false;
    }
    value = results[0];
    return true;
}

// ---- compare mode -------------------------------------------------------------------------

// walks a json pointer, "*" segments fan out over all elements / members, the end is set to "*"
static void IgnoreJson(json& node, const std::vector<std::string>& segments, size_t index)
{
    if (index == segments.size())
    {
        node = "*";
        return;
    }
    const std::string& segment = segments[index];
    if (segment == "*")
    {
        if (node.is_array() || node.is_object())
        {
            for (auto& child : node) IgnoreJson(child, segments, index + 1);
        }
    }
    else if (node.is_object())
    {
        auto it = node.find(segment);
        if (it != node.end()) IgnoreJson(*it, segments, index + 1);
    }
    else if (node.is_array())
    {
        if (!segment.empty() && segment.find_first_not_of("0123456789") == std::string::npos)
        {
            size_t i = std::stoul(segment);
            if (i < node.size()) IgnoreJson(node[i], segments, index + 1);
        }
    }
}

static std::vector<std::string> PointerSegments(const std::string& pointer)
{
    std::vector<std::string> segments;
    size_t pos = 0;
    while (pos < pointer.size() && pointer[pos] == '/')
    {
        size_t next = pointer.find('/', pos + 1);
        std::string segment = pointer.substr(pos + 1, next == std::string::npos ? std::string::npos : next - pos - 1);
        // json pointer escapes: ~1 is '/', ~0 is '~'
        size_t t;
        while ((t = segment.find("~1")) != std::string::npos) segment.replace(t, 2, "/");
        while ((t = segment.find("~0")) != std::string::npos) segment.replace(t, 2, "~");
        segments.push_back(segment);
        if (next == std::string::npos) break;
        pos = next;
    }
    return segments;
}

// pugixml writes into this to get the document as a string
struct StringWriter : pugi::xml_writer
{
    std::string result;
    void write(const void* data, size_t size) override { result.append(static_cast<const char*>(data), size); }
};

std::string NormalizeForCompare(const std::string& body, const std::vector<std::string>& ignores)
{
    size_t start = body.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";

    if (body[start] == '<')
    {
        pugi::xml_document doc;
        if (doc.load_string(body.c_str()))
        {
            for (const std::string& ignore : ignores)
            {
                if (StartsWith(ignore, "json:") || StartsWith(ignore, "regex:")) continue;
                std::string xpath = StartsWith(ignore, "xpath:") ? ignore.substr(6) : ignore;
                try
                {
                    for (const pugi::xpath_node& found : doc.select_nodes(xpath.c_str()))
                    {
                        if (found.attribute())
                        {
                            found.attribute().set_value("*");
                        }
                        else
                        {
                            pugi::xml_node node = found.node();
                            while (node.first_child()) node.remove_child(node.first_child());
                            node.append_child(pugi::node_pcdata).set_value("*");
                        }
                    }
                }
                catch (const pugi::xpath_exception&)
                {
                    // a bad ignore expression is reported once by the caller, here it just does nothing
                }
            }
            StringWriter writer;
            doc.save(writer, "  ", pugi::format_indent | pugi::format_no_declaration);
            return writer.result;
        }
    }
    else if (body[start] == '{' || body[start] == '[')
    {
        json doc = json::parse(body, nullptr, false);
        if (!doc.is_discarded())
        {
            for (const std::string& ignore : ignores)
            {
                if (StartsWith(ignore, "json:"))
                {
                    IgnoreJson(doc, PointerSegments(ignore.substr(5)), 0);
                }
            }
            return doc.dump(2);
        }
    }
    return body; // plain text, compared as is
}

std::string ApplyRegexIgnores(const std::string& text, const std::vector<std::string>& ignores, std::string& error)
{
    std::string result = text;
    for (const std::string& ignore : ignores)
    {
        if (!StartsWith(ignore, "regex:")) continue;
        try
        {
            result = std::regex_replace(result, std::regex(ignore.substr(6)), "*");
        }
        catch (const std::regex_error& e)
        {
            error = "bad ignore regex " + ignore.substr(6) + ": " + e.what();
        }
    }
    return result;
}

static std::vector<std::string> SplitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string line;
    for (char c : text)
    {
        if (c == '\n')
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
            line.clear();
        }
        else
        {
            line += c;
        }
    }
    if (!line.empty() || lines.empty()) lines.push_back(line);
    return lines;
}

static std::string DiffLine(char sign, size_t number, const std::string& text)
{
    const size_t maxWidth = 200;
    std::string shown = text.size() > maxWidth ? text.substr(0, maxWidth) + "..." : text;
    return std::string(1, sign) + " " + std::to_string(number) + ": " + shown;
}

std::vector<std::string> LineDiff(const std::string& a, const std::string& b, size_t maxLines)
{
    std::vector<std::string> la = SplitLines(a), lb = SplitLines(b);
    std::vector<std::string> out;

    // equal lines at the start and the end do not need the expensive part
    size_t prefix = 0;
    while (prefix < la.size() && prefix < lb.size() && la[prefix] == lb[prefix]) prefix++;
    size_t suffix = 0;
    while (suffix < la.size() - prefix && suffix < lb.size() - prefix &&
           la[la.size() - 1 - suffix] == lb[lb.size() - 1 - suffix]) suffix++;

    size_t n = la.size() - prefix - suffix;
    size_t m = lb.size() - prefix - suffix;

    if (n * m <= 4000000)
    {
        // longest common subsequence on the middle part, then walk it to list removed / added lines
        std::vector<std::vector<unsigned>> lcs(n + 1, std::vector<unsigned>(m + 1, 0));
        for (size_t i = n; i-- > 0;)
        {
            for (size_t j = m; j-- > 0;)
            {
                lcs[i][j] = la[prefix + i] == lb[prefix + j] ? lcs[i + 1][j + 1] + 1
                                                             : std::max(lcs[i + 1][j], lcs[i][j + 1]);
            }
        }
        size_t i = 0, j = 0;
        while (i < n || j < m)
        {
            if (i < n && j < m && la[prefix + i] == lb[prefix + j]) { i++; j++; }
            else if (i < n && (j == m || lcs[i + 1][j] >= lcs[i][j + 1]))
            {
                out.push_back(DiffLine('-', prefix + i + 1, la[prefix + i]));
                i++;
            }
            else
            {
                out.push_back(DiffLine('+', prefix + j + 1, lb[prefix + j]));
                j++;
            }
        }
    }
    else
    {
        // very large difference: just list both middle parts
        for (size_t i = 0; i < n; i++) out.push_back(DiffLine('-', prefix + i + 1, la[prefix + i]));
        for (size_t j = 0; j < m; j++) out.push_back(DiffLine('+', prefix + j + 1, lb[prefix + j]));
    }

    if (out.size() > maxLines)
    {
        size_t more = out.size() - maxLines;
        out.resize(maxLines);
        out.push_back("... " + std::to_string(more) + " more different lines");
    }
    return out;
}

bool WildcardMatch(const std::string& pattern, const std::string& text)
{
    // classic two pointer wildcard match with backtracking on the last '*'
    size_t p = 0, t = 0, starP = std::string::npos, starT = 0;
    while (t < text.size())
    {
        if (p < pattern.size() && (pattern[p] == '?' ||
            std::tolower((unsigned char)pattern[p]) == std::tolower((unsigned char)text[t])))
        {
            p++;
            t++;
        }
        else if (p < pattern.size() && pattern[p] == '*')
        {
            starP = p++;
            starT = t;
        }
        else if (starP != std::string::npos)
        {
            p = starP + 1;
            t = ++starT;
        }
        else
        {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') p++;
    return p == pattern.size();
}
