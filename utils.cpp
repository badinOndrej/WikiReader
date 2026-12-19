#include "utils.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

std::string trim_whitespace(const std::string &s)
{
    size_t start = 0;
    while (start < s.size() && (unsigned char)s[start] <= 0x20)
        start++;
    size_t end = s.size();
    while (end > start && (unsigned char)s[end - 1] <= 0x20)
        end--;
    return s.substr(start, end - start);
}

std::string collapse_whitespace(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    bool in_ws = false;
    for (size_t i = 0; i < s.size(); i++)
    {
        unsigned char c = (unsigned char)s[i];
        // Handle UTF-8 non-breaking space U+00A0 (C2 A0)
        if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xA0)
        {
            if (!in_ws)
            {
                out.push_back(' ');
                in_ws = true;
            }
            i++;
            continue;
        }
        if (c <= 0x20)
        {
            if (!in_ws)
            {
                out.push_back(' ');
                in_ws = true;
            }
        }
        else
        {
            out.push_back((char)c);
            in_ws = false;
        }
    }
    return out;
}

std::string to_lower_ascii(const std::string &s)
{
    std::string out = s;
    for (size_t i = 0; i < out.size(); i++)
    {
        if (out[i] >= 'A' && out[i] <= 'Z')
            out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

std::string to_upper_ascii(const std::string &s)
{
    std::string out = s;
    for (size_t i = 0; i < out.size(); i++)
    {
        if (out[i] >= 'a' && out[i] <= 'z')
            out[i] = (char)(out[i] - 'a' + 'A');
    }
    return out;
}

std::string url_encode(const std::string &s)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 2);
    for (size_t i = 0; i < s.size(); i++)
    {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
        {
            out.push_back((char)c);
        }
        else
        {
            out.push_back('%');
            out.push_back(hex[(c >> 4) & 0x0F]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string url_decode(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '%' && i + 2 < s.size())
        {
            int hi = hex_val(s[i + 1]);
            int lo = hex_val(s[i + 2]);
            if (hi >= 0 && lo >= 0)
            {
                out.push_back((char)((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        else if (s[i] == '+')
        {
            out.push_back(' ');
            continue;
        }
        out.push_back(s[i]);
    }
    return out;
}

static void append_utf8(std::string &out, unsigned int cp)
{
    if (cp <= 0x7F)
    {
        out.push_back((char)cp);
    }
    else if (cp <= 0x7FF)
    {
        out.push_back((char)(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0xFFFF)
    {
        out.push_back((char)(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0x10FFFF)
    {
        out.push_back((char)(0xF0 | ((cp >> 18) & 0x07)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

std::string decode_html_entities(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '&')
        {
            size_t semi = s.find(';', i + 1);
            if (semi != std::string::npos && semi - i <= 12)
            {
                std::string ent = s.substr(i + 1, semi - i - 1);
                if (ent == "amp") { out.push_back('&'); i = semi; continue; }
                if (ent == "lt") { out.push_back('<'); i = semi; continue; }
                if (ent == "gt") { out.push_back('>'); i = semi; continue; }
                if (ent == "quot") { out.push_back('"'); i = semi; continue; }
                if (ent == "apos" || ent == "#39") { out.push_back('\''); i = semi; continue; }
                if (ent == "nbsp") { out.push_back(' '); i = semi; continue; }
                if (ent == "ndash") { out += "\xE2\x80\x93"; i = semi; continue; }
                if (ent == "mdash") { out += "\xE2\x80\x94"; i = semi; continue; }
                if (ent == "hellip") { out += "..."; i = semi; continue; }
                if (!ent.empty() && ent[0] == '#')
                {
                    unsigned long cp = 0;
                    if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X'))
                        cp = strtoul(ent.c_str() + 2, NULL, 16);
                    else if (ent.size() > 1)
                        cp = strtoul(ent.c_str() + 1, NULL, 10);
                    if (cp > 0 && cp <= 0x10FFFF)
                    {
                        append_utf8(out, (unsigned int)cp);
                        i = semi;
                        continue;
                    }
                }
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string strip_html_tags(const std::string &html)
{
    std::string out;
    out.reserve(html.size());
    bool in_tag = false;
    for (size_t i = 0; i < html.size(); i++)
    {
        if (html[i] == '<')
            in_tag = true;
        else if (html[i] == '>')
            in_tag = false;
        else if (!in_tag)
            out.push_back(html[i]);
    }
    return trim_whitespace(collapse_whitespace(decode_html_entities(out)));
}

std::string format_timestamp(time_t t)
{
    if (t <= 0) return "";
    struct tm tm_val;
    localtime_r(&t, &tm_val);
    char buf[64];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d",
             tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
             tm_val.tm_hour, tm_val.tm_min);
    return std::string(buf);
}

std::string normalize_wiki_title(const std::string &title)
{
    std::string out = trim_whitespace(title);
    for (size_t i = 0; i < out.size(); i++)
    {
        if (out[i] == '_')
            out[i] = ' ';
    }
    return out;
}

std::string sanitize_lang_code(const std::string &lang)
{
    std::string out;
    for (size_t i = 0; i < lang.size(); i++)
    {
        char c = lang[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-')
        {
            if (c >= 'A' && c <= 'Z')
                c = (char)(c - 'A' + 'a');
            out.push_back(c);
        }
    }
    if (out.empty() || out.size() > 16)
        return "en";
    return out;
}

bool starts_with_ci(const std::string &s, const std::string &prefix)
{
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); i++)
    {
        char a = s[i];
        char b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

size_t utf8_next_char(const std::string &s, size_t pos)
{
    if (pos >= s.size()) return s.size();
    unsigned char c = (unsigned char)s[pos];
    size_t len = 1;
    if ((c & 0x80) == 0x00) len = 1;
    else if ((c & 0xE0) == 0xC0) len = 2;
    else if ((c & 0xF0) == 0xE0) len = 3;
    else if ((c & 0xF8) == 0xF0) len = 4;
    return std::min(s.size(), pos + len);
}
