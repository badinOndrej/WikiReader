#include "json.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace
{
struct Parser
{
    const char *s;
    size_t len;
    size_t pos;
    std::string err;

    Parser(const std::string &in) : s(in.c_str()), len(in.size()), pos(0) {}

    void skip_ws()
    {
        while (pos < len)
        {
            unsigned char c = (unsigned char)s[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                pos++;
            else
                break;
        }
    }

    bool match(const char *lit)
    {
        size_t i = 0;
        while (lit[i])
        {
            if (pos + i >= len || s[pos + i] != lit[i])
                return false;
            i++;
        }
        pos += i;
        return true;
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

    bool parse_hex4(unsigned int &out)
    {
        if (pos + 4 > len) return false;
        out = 0;
        for (int i = 0; i < 4; i++)
        {
            char c = s[pos++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= (unsigned int)(c - '0');
            else if (c >= 'a' && c <= 'f') out |= (unsigned int)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= (unsigned int)(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parse_string(std::string &out)
    {
        if (pos >= len || s[pos] != '"')
        {
            err = "expected '\"'";
            return false;
        }
        pos++;
        out.clear();
        while (pos < len)
        {
            char c = s[pos++];
            if (c == '"')
                return true;
            if (c == '\\')
            {
                if (pos >= len) { err = "truncated escape"; return false; }
                char esc = s[pos++];
                switch (esc)
                {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u':
                {
                    unsigned int u1 = 0;
                    if (!parse_hex4(u1)) { err = "invalid \\u escape"; return false; }
                    if (u1 >= 0xD800 && u1 <= 0xDBFF)
                    {
                        if (pos + 2 <= len && s[pos] == '\\' && s[pos + 1] == 'u')
                        {
                            pos += 2;
                            unsigned int u2 = 0;
                            if (parse_hex4(u2) && u2 >= 0xDC00 && u2 <= 0xDFFF)
                            {
                                unsigned int cp = 0x10000 + (((u1 - 0xD800) << 10) | (u2 - 0xDC00));
                                append_utf8(out, cp);
                                break;
                            }
                        }
                    }
                    append_utf8(out, u1);
                    break;
                }
                default:
                    out.push_back(esc);
                    break;
                }
            }
            else
            {
                out.push_back(c);
            }
        }
        err = "unterminated string";
        return false;
    }

    bool parse_number(JsonValue &out)
    {
        const char *start = s + pos;
        char *endp = NULL;
        double v = strtod(start, &endp);
        if (endp == start)
        {
            err = "invalid number";
            return false;
        }
        pos = (size_t)(endp - s);
        out.type = JsonValue::TYPE_NUMBER;
        out.num_val = v;
        return true;
    }

    bool parse_array(JsonValue &out, int depth)
    {
        if (depth > 64) { err = "max nesting depth"; return false; }
        pos++; // skip '['
        out.type = JsonValue::TYPE_ARRAY;
        out.arr_val.clear();
        skip_ws();
        if (pos < len && s[pos] == ']')
        {
            pos++;
            return true;
        }
        while (pos < len)
        {
            skip_ws();
            JsonValue elem;
            if (!parse_value(elem, depth + 1)) return false;
            out.arr_val.push_back(elem);
            skip_ws();
            if (pos < len && s[pos] == ',')
            {
                pos++;
                continue;
            }
            if (pos < len && s[pos] == ']')
            {
                pos++;
                return true;
            }
            err = "expected ',' or ']'";
            return false;
        }
        err = "unterminated array";
        return false;
    }

    bool parse_object(JsonValue &out, int depth)
    {
        if (depth > 64) { err = "max nesting depth"; return false; }
        pos++; // skip '{'
        out.type = JsonValue::TYPE_OBJECT;
        out.obj_val.clear();
        skip_ws();
        if (pos < len && s[pos] == '}')
        {
            pos++;
            return true;
        }
        while (pos < len)
        {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (pos >= len || s[pos] != ':')
            {
                err = "expected ':'";
                return false;
            }
            pos++;
            skip_ws();
            JsonValue val;
            if (!parse_value(val, depth + 1)) return false;
            out.obj_val[key] = val;
            skip_ws();
            if (pos < len && s[pos] == ',')
            {
                pos++;
                continue;
            }
            if (pos < len && s[pos] == '}')
            {
                pos++;
                return true;
            }
            err = "expected ',' or '}'";
            return false;
        }
        err = "unterminated object";
        return false;
    }

    bool parse_value(JsonValue &out, int depth)
    {
        skip_ws();
        if (pos >= len)
        {
            err = "unexpected end of JSON";
            return false;
        }
        char c = s[pos];
        if (c == '"')
        {
            out.type = JsonValue::TYPE_STRING;
            return parse_string(out.str_val);
        }
        if (c == '{') return parse_object(out, depth);
        if (c == '[') return parse_array(out, depth);
        if (c == 't' && match("true"))
        {
            out.type = JsonValue::TYPE_BOOL;
            out.bool_val = true;
            return true;
        }
        if (c == 'f' && match("false"))
        {
            out.type = JsonValue::TYPE_BOOL;
            out.bool_val = false;
            return true;
        }
        if (c == 'n' && match("null"))
        {
            out.type = JsonValue::TYPE_NULL;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9'))
        {
            return parse_number(out);
        }
        err = "unexpected token";
        return false;
    }
};
} // namespace

bool json_parse(const std::string &input, JsonValue &out, std::string *err_out)
{
    Parser p(input);
    if (!p.parse_value(out, 0))
    {
        if (err_out) *err_out = p.err;
        return false;
    }
    return true;
}

std::string json_escape_string(const std::string &s)
{
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('"');
    for (size_t i = 0; i < s.size(); i++)
    {
        unsigned char c = (unsigned char)s[i];
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20)
            {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", (unsigned int)c);
                out += buf;
            }
            else
            {
                out.push_back((char)c);
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}
