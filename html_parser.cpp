#include "html_parser.h"
#include "math_layout.h"
#include "utils.h"

#include <libxml/HTMLparser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace
{
std::string get_attr(xmlNode *node, const char *name)
{
    if (!node) return "";
    xmlChar *val = xmlGetProp(node, (const xmlChar *)name);
    if (!val) return "";
    std::string out((const char *)val);
    xmlFree(val);
    return out;
}

bool has_class(const std::string &cls_attr, const char *needle)
{
    if (cls_attr.empty() || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    size_t pos = 0;
    while (pos < cls_attr.size())
    {
        while (pos < cls_attr.size() && (unsigned char)cls_attr[pos] <= 0x20)
            pos++;
        size_t start = pos;
        while (pos < cls_attr.size() && (unsigned char)cls_attr[pos] > 0x20)
            pos++;
        if (pos - start == nlen && cls_attr.compare(start, nlen, needle) == 0)
            return true;
    }
    return false;
}

bool has_any_skip_class(const std::string &cls)
{
    if (cls.empty()) return false;
    static const char *skip_classes[] = {
        "mw-editsection", "navbox", "navbox-styles", "vertical-navbox",
        "sistersitebox", "noprint", "nomobile", "metadata",
        "ambox", "tmbox", "ombox", "cmbox", "fmbox", "mbox-small",
        "toc", "mw-empty-elt", "catlinks", "mw-jump-link", "mw-indicators",
        "mw-cite-backlink", "Z3988", "magnify", "shortdescription", "authority-control",
        "portalbox", "side-box", "barbox", "mw-kartographer-map",
        "reference-accessdate", "mw-ext-cite-error", "stub"
    };
    for (size_t i = 0; i < sizeof(skip_classes) / sizeof(skip_classes[0]); i++)
    {
        if (has_class(cls, skip_classes[i]))
            return true;
    }
    return false;
}

bool is_non_article_namespace(const std::string &title)
{
    size_t colon = title.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    std::string ns = to_lower_ascii(title.substr(0, colon));
    static const char *blocked[] = {
        "file", "image", "special", "help", "category", "wikipedia",
        "template", "talk", "portal", "user", "module", "mediawiki",
        "draft", "timedtext", "book", "media",
        // Czech & common European namespaces
        "soubor", "speciální", "nápověda", "kategorie",
        "wikipedie", "šablona", "diskuse", "portál", "wikipedista",
        "modul", "datei", "spezial", "hilfe", "vorlage", "benutzer",
        "fichier", "spécial", "aide", "catégorie", "modèle"
    };
    for (size_t i = 0; i < sizeof(blocked) / sizeof(blocked[0]); i++)
    {
        if (ns == blocked[i])
            return true;
    }
    return false;
}

bool is_useful_image_url(const std::string &url, int w_attr, int h_attr)
{
    if (url.empty()) return false;
    if ((w_attr > 0 && w_attr < 55) || (h_attr > 0 && h_attr < 45))
        return false;
    std::string lower = to_lower_ascii(url);
    if (lower.find(".svg") != std::string::npos && lower.find(".png") == std::string::npos)
        return false; // raw un-rasterized SVG
    if (lower.find("static/images") != std::string::npos)
        return false;
    if (lower.find("question_book") != std::string::npos ||
        lower.find("wiki_letter") != std::string::npos ||
        lower.find("ambox_") != std::string::npos ||
        lower.find("commons-logo") != std::string::npos ||
        lower.find("wiktionary-logo") != std::string::npos ||
        lower.find("wikiquote-logo") != std::string::npos ||
        lower.find("oojs_ui_icon") != std::string::npos ||
        lower.find("loudspeaker") != std::string::npos ||
        lower.find("flag_of_") != std::string::npos ||
        lower.find("icon_") != std::string::npos ||
        lower.find("crystal_clear") != std::string::npos ||
        lower.find("edit-clear") != std::string::npos ||
        lower.find("semi-protection") != std::string::npos ||
        lower.find("padlock") != std::string::npos)
        return false;
    return true;
}

// ============================================================================
// LaTeX Math -> Clean Unicode Mathematical Notation
// ============================================================================
bool to_unicode_superscript(const std::string &in, std::string &out)
{
    out.clear();
    if (in.empty()) return false;
    for (size_t i = 0; i < in.size(); i++)
    {
        switch (in[i])
        {
        case '0': out += "⁰"; break;
        case '1': out += "¹"; break;
        case '2': out += "²"; break;
        case '3': out += "³"; break;
        case '4': out += "⁴"; break;
        case '5': out += "⁵"; break;
        case '6': out += "⁶"; break;
        case '7': out += "⁷"; break;
        case '8': out += "⁸"; break;
        case '9': out += "⁹"; break;
        case '+': out += "⁺"; break;
        case '-': out += "⁻"; break;
        case '=': out += "⁼"; break;
        case '(': out += "⁽"; break;
        case ')': out += "⁾"; break;
        case 'n': out += "ⁿ"; break;
        case 'i': out += "ⁱ"; break;
        case ' ': break;
        default: return false;
        }
    }
    return !out.empty();
}

bool to_unicode_subscript(const std::string &in, std::string &out)
{
    out.clear();
    if (in.empty()) return false;
    for (size_t i = 0; i < in.size(); i++)
    {
        switch (in[i])
        {
        case '0': out += "₀"; break;
        case '1': out += "₁"; break;
        case '2': out += "₂"; break;
        case '3': out += "₃"; break;
        case '4': out += "₄"; break;
        case '5': out += "₅"; break;
        case '6': out += "₆"; break;
        case '7': out += "₇"; break;
        case '8': out += "₈"; break;
        case '9': out += "₉"; break;
        case '+': out += "₊"; break;
        case '-': out += "₋"; break;
        case '=': out += "₌"; break;
        case '(': out += "₍"; break;
        case ')': out += "₎"; break;
        case 'a': out += "ₐ"; break;
        case 'e': out += "ₑ"; break;
        case 'i': out += "ᵢ"; break;
        case 'j': out += "ⱼ"; break;
        case 'k': out += "ₖ"; break;
        case 'm': out += "ₘ"; break;
        case 'n': out += "ₙ"; break;
        case 'o': out += "ₒ"; break;
        case 'p': out += "ₚ"; break;
        case 'r': out += "ᵣ"; break;
        case 's': out += "ₛ"; break;
        case 't': out += "ₜ"; break;
        case 'u': out += "ᵤ"; break;
        case 'v': out += "ᵥ"; break;
        case 'x': out += "ₓ"; break;
        case ' ': break;
        default: return false;
        }
    }
    return !out.empty();
}

std::string latex_symbol_lookup(const std::string &cmd)
{
    static std::map<std::string, std::string> tbl;
    if (tbl.empty())
    {
        // Lowercase Greek
        tbl["alpha"] = "α"; tbl["beta"] = "β"; tbl["gamma"] = "γ"; tbl["delta"] = "δ";
        tbl["epsilon"] = "ε"; tbl["varepsilon"] = "ε"; tbl["zeta"] = "ζ"; tbl["eta"] = "η";
        tbl["theta"] = "θ"; tbl["vartheta"] = "ϑ"; tbl["iota"] = "ι"; tbl["kappa"] = "κ";
        tbl["lambda"] = "λ"; tbl["mu"] = "μ"; tbl["nu"] = "ν"; tbl["xi"] = "ξ";
        tbl["pi"] = "π"; tbl["varpi"] = "ϖ"; tbl["rho"] = "ρ"; tbl["varrho"] = "ρ";
        tbl["sigma"] = "σ"; tbl["varsigma"] = "ς"; tbl["tau"] = "τ"; tbl["upsilon"] = "υ";
        tbl["phi"] = "φ"; tbl["varphi"] = "φ"; tbl["chi"] = "χ"; tbl["psi"] = "ψ";
        tbl["omega"] = "ω";
        // Uppercase Greek
        tbl["Gamma"] = "Γ"; tbl["Delta"] = "Δ"; tbl["Theta"] = "Θ"; tbl["Lambda"] = "Λ";
        tbl["Xi"] = "Ξ"; tbl["Pi"] = "Π"; tbl["Sigma"] = "Σ"; tbl["Upsilon"] = "Υ";
        tbl["Phi"] = "Φ"; tbl["Psi"] = "Ψ"; tbl["Omega"] = "Ω";
        // Operators & Relations
        tbl["times"] = "×"; tbl["cdot"] = "·"; tbl["cdots"] = "⋯"; tbl["ldots"] = "…";
        tbl["dots"] = "…"; tbl["pm"] = "±"; tbl["mp"] = "∓"; tbl["div"] = "÷";
        tbl["neq"] = "≠"; tbl["ne"] = "≠"; tbl["leq"] = "≤"; tbl["le"] = "≤";
        tbl["geq"] = "≥"; tbl["ge"] = "≥"; tbl["ll"] = "≪"; tbl["gg"] = "≫";
        tbl["approx"] = "≈"; tbl["equiv"] = "≡"; tbl["cong"] = "≅"; tbl["sim"] = "∼";
        tbl["simeq"] = "≃"; tbl["propto"] = "∝"; tbl["infty"] = "∞";
        tbl["partial"] = "∂"; tbl["nabla"] = "∇"; tbl["sum"] = "∑"; tbl["prod"] = "∏";
        tbl["int"] = "∫"; tbl["iint"] = "∬"; tbl["iiint"] = "∭"; tbl["oint"] = "∮";
        tbl["to"] = "→"; tbl["rightarrow"] = "→"; tbl["longrightarrow"] = "→";
        tbl["leftarrow"] = "←"; tbl["leftrightarrow"] = "↔";
        tbl["Rightarrow"] = "⇒"; tbl["implies"] = "⇒"; tbl["Leftarrow"] = "⇐";
        tbl["Leftrightarrow"] = "⇔"; tbl["iff"] = "⇔"; tbl["mapsto"] = "↦";
        tbl["in"] = "∈"; tbl["notin"] = "∉"; tbl["ni"] = "∋";
        tbl["subset"] = "⊂"; tbl["subseteq"] = "⊆"; tbl["supset"] = "⊃"; tbl["supseteq"] = "⊇";
        tbl["cup"] = "∪"; tbl["cap"] = "∩"; tbl["bigcup"] = "⋃"; tbl["bigcap"] = "⋂";
        tbl["emptyset"] = "∅"; tbl["varnothing"] = "∅";
        tbl["forall"] = "∀"; tbl["exists"] = "∃"; tbl["nexists"] = "∄";
        tbl["neg"] = "¬"; tbl["lnot"] = "¬"; tbl["land"] = "∧"; tbl["wedge"] = "∧";
        tbl["lor"] = "∨"; tbl["vee"] = "∨";
        tbl["deg"] = "°"; tbl["circ"] = "∘"; tbl["bullet"] = "•";
        tbl["angle"] = "∠"; tbl["perp"] = "⊥"; tbl["parallel"] = "∥";
        tbl["hbar"] = "ℏ"; tbl["ell"] = "ℓ"; tbl["Re"] = "Re"; tbl["Im"] = "Im";
        tbl["aleph"] = "ℵ"; tbl["prime"] = "′"; tbl["dagger"] = "†";
        tbl["star"] = "⋆"; tbl["ast"] = "∗"; tbl["oplus"] = "⊕"; tbl["otimes"] = "⊗";
        tbl["langle"] = "⟨"; tbl["rangle"] = "⟩";
        tbl["lfloor"] = "⌊"; tbl["rfloor"] = "⌋"; tbl["lceil"] = "⌈"; tbl["rceil"] = "⌉";
        // Common function names
        tbl["sin"] = "sin"; tbl["cos"] = "cos"; tbl["tan"] = "tan"; tbl["cot"] = "cot";
        tbl["sec"] = "sec"; tbl["csc"] = "csc"; tbl["arcsin"] = "arcsin";
        tbl["arccos"] = "arccos"; tbl["arctan"] = "arctan";
        tbl["sinh"] = "sinh"; tbl["cosh"] = "cosh"; tbl["tanh"] = "tanh";
        tbl["log"] = "log"; tbl["ln"] = "ln"; tbl["exp"] = "exp";
        tbl["lim"] = "lim"; tbl["sup"] = "sup"; tbl["inf"] = "inf";
        tbl["max"] = "max"; tbl["min"] = "min"; tbl["det"] = "det";
        tbl["dim"] = "dim"; tbl["ker"] = "ker"; tbl["gcd"] = "gcd";
        tbl["mod"] = "mod"; tbl["bmod"] = "mod"; tbl["pmod"] = "mod";
        tbl["arg"] = "arg"; tbl["deg"] = "°";
    }
    std::map<std::string, std::string>::const_iterator it = tbl.find(cmd);
    return (it != tbl.end()) ? it->second : "";
}

std::string read_latex_group(const std::string &s, size_t &pos)
{
    while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r'))
        pos++;
    if (pos >= s.size()) return "";
    if (s[pos] == '{')
    {
        pos++;
        int depth = 1;
        size_t start = pos;
        while (pos < s.size() && depth > 0)
        {
            if (s[pos] == '\\' && pos + 1 < s.size()) { pos += 2; continue; }
            if (s[pos] == '{') depth++;
            else if (s[pos] == '}') depth--;
            if (depth > 0) pos++;
        }
        std::string inner = s.substr(start, pos - start);
        if (pos < s.size() && s[pos] == '}') pos++;
        return inner;
    }
    if (s[pos] == '\\')
    {
        size_t start = pos++;
        while (pos < s.size() && ((s[pos] >= 'a' && s[pos] <= 'z') || (s[pos] >= 'A' && s[pos] <= 'Z')))
            pos++;
        if (pos == start + 1 && pos < s.size()) pos++;
        return s.substr(start, pos - start);
    }
    size_t nxt = utf8_next_char(s, pos);
    std::string ch = s.substr(pos, nxt - pos);
    pos = nxt;
    return ch;
}

bool is_simple_math_atom(const std::string &s)
{
    if (s.empty()) return false;
    // Count UTF-8 characters: 1 char (e.g. 2, x, π) or short pure integer (e.g. 12) needs no parens
    size_t pos = 0;
    int chars = 0;
    bool all_digits = true;
    while (pos < s.size())
    {
        if (s[pos] < '0' || s[pos] > '9') all_digits = false;
        pos = utf8_next_char(s, pos);
        chars++;
    }
    return (chars == 1) || (all_digits && chars <= 4);
}

void append_utf8_cp(std::string &out, unsigned int cp)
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

// Normalize Unicode Mathematical Alphanumeric Symbols (U+1D400..U+1D7FF, e.g. 𝑨, 𝒙, 𝛂)
// into crisp BMP ASCII/Greek characters supported by all PocketBook & DejaVu fonts.
std::string normalize_math_alphanum(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size())
    {
        unsigned char c0 = (unsigned char)s[i];
        unsigned int cp = 0;
        size_t len = 1;
        if ((c0 & 0x80) == 0) { cp = c0; len = 1; }
        else if ((c0 & 0xE0) == 0xC0 && i + 1 < s.size())
        {
            cp = ((c0 & 0x1Fu) << 6) | ((unsigned char)s[i + 1] & 0x3Fu);
            len = 2;
        }
        else if ((c0 & 0xF0) == 0xE0 && i + 2 < s.size())
        {
            cp = ((c0 & 0x0Fu) << 12) | (((unsigned char)s[i + 1] & 0x3Fu) << 6) |
                 ((unsigned char)s[i + 2] & 0x3Fu);
            len = 3;
        }
        else if ((c0 & 0xF8) == 0xF0 && i + 3 < s.size())
        {
            cp = ((c0 & 0x07u) << 18) | (((unsigned char)s[i + 1] & 0x3Fu) << 12) |
                 (((unsigned char)s[i + 2] & 0x3Fu) << 6) | ((unsigned char)s[i + 3] & 0x3Fu);
            len = 4;
        }

        // Invisible MathML operators (Function Application U+2061, Invisible Times U+2062, etc.)
        if (cp >= 0x2061 && cp <= 0x2064)
        {
            i += len;
            continue;
        }

        // Plane-1 Mathematical Alphanumeric Symbols (U+1D400..U+1D7FF)
        if (cp >= 0x1D400 && cp <= 0x1D7FF)
        {
            unsigned int mapped = 0;
            // 13 Latin styled blocks of 52 chars each: U+1D400 .. U+1D6A3
            if (cp <= 0x1D6A3)
            {
                unsigned int off = (cp - 0x1D400) % 52;
                mapped = (off < 26) ? ('A' + off) : ('a' + (off - 26));
            }
            else if (cp == 0x1D6A4) mapped = 'i'; // dotless i
            else if (cp == 0x1D6A5) mapped = 'j'; // dotless j
            // 5 Greek styled blocks of 58 chars each: U+1D6A8 .. U+1D7C9
            else if (cp >= 0x1D6A8 && cp <= 0x1D7C9)
            {
                unsigned int off = (cp - 0x1D6A8) % 58;
                if (off < 25) mapped = 0x0391 + off;       // Α..Ω
                else if (off == 25) mapped = 0x2207;       // ∇
                else if (off >= 26 && off <= 50) mapped = 0x03B1 + (off - 26); // α..ω
                else if (off == 51) mapped = 0x2202;       // ∂
                else if (off == 52) mapped = 0x03B5;       // ε
                else if (off == 53) mapped = 0x03B8;       // θ
                else if (off == 54) mapped = 0x03BA;       // κ
                else if (off == 55) mapped = 0x03C6;       // φ
                else if (off == 56) mapped = 0x03C1;       // ρ
                else if (off == 57) mapped = 0x03C0;       // π
            }
            // 5 Digit styled blocks of 10 chars each: U+1D7CE .. U+1D7FF
            else if (cp >= 0x1D7CE && cp <= 0x1D7FF)
            {
                mapped = '0' + ((cp - 0x1D7CE) % 10);
            }

            if (mapped != 0)
            {
                append_utf8_cp(out, mapped);
                i += len;
                continue;
            }
        }

        out.append(s, i, len);
        i += len;
    }
    return out;
}

std::vector<xmlNode *> element_children(xmlNode *node)
{
    std::vector<xmlNode *> ch;
    for (xmlNode *c = node ? node->children : NULL; c != NULL; c = c->next)
    {
        if (c->type == XML_ELEMENT_NODE)
            ch.push_back(c);
    }
    return ch;
}

bool is_spaced_math_operator(const std::string &op)
{
    return op == "=" || op == "+" || op == "-" || op == "−" || op == "×" ||
           op == "·" || op == "⋅" || op == "±" || op == "∓" || op == "÷" ||
           op == "≠" || op == "≤" || op == "≥" || op == "≈" || op == "≡" ||
           op == "∼" || op == "→" || op == "←" || op == "↔" || op == "⇒" ||
           op == "⇔" || op == "↦" || op == "∈" || op == "∉" || op == "⊂" ||
           op == "⊆" || op == "∪" || op == "∩" || op == "<" || op == ">";
}

std::string render_mathml_node(xmlNode *node, bool multiline, int depth)
{
    if (!node || depth > 40) return "";
    if (node->type == XML_TEXT_NODE)
    {
        if (!node->content) return "";
        return normalize_math_alphanum(collapse_whitespace((const char *)node->content));
    }
    if (node->type != XML_ELEMENT_NODE) return "";

    std::string tag = to_lower_ascii((const char *)node->name);
    if (tag == "mphantom" || tag == "annotation" || tag == "annotation-xml" || tag == "merror")
        return "";

    if (tag == "mspace")
        return " ";

    if (tag == "mi" || tag == "mn" || tag == "mtext")
    {
        xmlChar *txt = xmlNodeGetContent(node);
        if (!txt) return "";
        std::string s = trim_whitespace(normalize_math_alphanum((const char *)txt));
        xmlFree(txt);
        return s;
    }

    if (tag == "mo")
    {
        xmlChar *txt = xmlNodeGetContent(node);
        if (!txt) return "";
        std::string s = trim_whitespace(normalize_math_alphanum((const char *)txt));
        xmlFree(txt);
        if (s.empty()) return "";
        if (is_spaced_math_operator(s))
            return " " + s + " ";
        if (s == "," || s == ";")
            return s + " ";
        return s;
    }

    std::vector<xmlNode *> ch = element_children(node);

    if (tag == "msub" && ch.size() >= 2)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string sub = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        std::string uni;
        if (to_unicode_subscript(sub, uni))
            return base + uni;
        if (!sub.empty())
            return base + (is_simple_math_atom(sub) ? ("_" + sub) : ("_(" + sub + ")"));
        return base;
    }

    if (tag == "msup" && ch.size() >= 2)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string sup = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        std::string uni;
        if (to_unicode_superscript(sup, uni))
            return base + uni;
        if (!sup.empty())
            return base + (is_simple_math_atom(sup) ? ("^" + sup) : ("^(" + sup + ")"));
        return base;
    }

    if ((tag == "msubsup" || tag == "munderover") && ch.size() >= 3)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string sub = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        std::string sup = trim_whitespace(render_mathml_node(ch[2], false, depth + 1));
        std::string out = base;
        std::string usub, usup;
        if (!sub.empty())
        {
            if (to_unicode_subscript(sub, usub)) out += usub;
            else out += (is_simple_math_atom(sub) ? ("_" + sub) : ("_(" + sub + ")"));
        }
        if (!sup.empty())
        {
            if (to_unicode_superscript(sup, usup)) out += usup;
            else out += (is_simple_math_atom(sup) ? ("^" + sup) : ("^(" + sup + ")"));
        }
        return out + " ";
    }

    if (tag == "munder" && ch.size() >= 2)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string under = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        if (under.empty() || under == "‾" || under == "_") return base;
        std::string usub;
        if (to_unicode_subscript(under, usub)) return base + usub;
        return base + "_(" + under + ")";
    }

    if (tag == "mover" && ch.size() >= 2)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string over = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        if (over == "→" || over == "⃗") return base + "→";
        if (over == "^" || over == "ˆ") return base + "^";
        if (over == "~" || over == "˜") return base + "~";
        if (over == "¯" || over == "‾" || over == "−" || over == "-") return base + "̄";
        return base;
    }

    if (tag == "mfrac" && ch.size() >= 2)
    {
        std::string num = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string den = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        std::string nstr = is_simple_math_atom(num) ? num : ("(" + num + ")");
        std::string dstr = is_simple_math_atom(den) ? den : ("(" + den + ")");
        return nstr + "/" + dstr;
    }

    if (tag == "msqrt")
    {
        std::string inner;
        for (size_t i = 0; i < ch.size(); i++)
            inner += render_mathml_node(ch[i], false, depth + 1);
        inner = trim_whitespace(inner);
        return is_simple_math_atom(inner) ? ("√" + inner) : ("√(" + inner + ")");
    }

    if (tag == "mroot" && ch.size() >= 2)
    {
        std::string base = trim_whitespace(render_mathml_node(ch[0], false, depth + 1));
        std::string idx = trim_whitespace(render_mathml_node(ch[1], false, depth + 1));
        std::string uidx;
        std::string pfx = to_unicode_superscript(idx, uidx) ? uidx : idx;
        return pfx + "√" + (is_simple_math_atom(base) ? base : ("(" + base + ")"));
    }

    if (tag == "mfenced")
    {
        std::string open = get_attr(node, "open");
        std::string close = get_attr(node, "close");
        if (open.empty()) open = "(";
        if (close.empty()) close = ")";
        std::string inner;
        for (size_t i = 0; i < ch.size(); i++)
        {
            if (i > 0) inner += ", ";
            inner += trim_whitespace(render_mathml_node(ch[i], false, depth + 1));
        }
        return open + inner + close;
    }

    if (tag == "mtable")
    {
        std::vector<std::string> rows_out;
        for (size_t r = 0; r < ch.size(); r++)
        {
            if (to_lower_ascii((const char *)ch[r]->name) != "mtr" &&
                to_lower_ascii((const char *)ch[r]->name) != "mlabeledtr")
                continue;
            std::vector<xmlNode *> tds = element_children(ch[r]);
            std::string row_s;
            for (size_t c = 0; c < tds.size(); c++)
            {
                std::string cell = trim_whitespace(render_mathml_node(tds[c], false, depth + 1));
                if (cell.empty()) continue;
                if (!row_s.empty())
                    row_s += (multiline ? "   " : ", ");
                row_s += cell;
            }
            if (!row_s.empty())
                rows_out.push_back(row_s);
        }
        if (rows_out.empty()) return "";
        if (multiline && rows_out.size() > 1)
        {
            std::string joined;
            for (size_t r = 0; r < rows_out.size(); r++)
            {
                if (r > 0) joined += "\n";
                joined += rows_out[r];
            }
            return joined;
        }
        std::string joined;
        for (size_t r = 0; r < rows_out.size(); r++)
        {
            if (r > 0) joined += " ; ";
            joined += rows_out[r];
        }
        return joined;
    }

    // Default container: <math>, <mrow>, <mstyle>, <semantics>, <mtd>, <mpadded>, etc.
    std::string out;
    for (xmlNode *c = node->children; c != NULL; c = c->next)
    {
        std::string part = render_mathml_node(c, multiline, depth + 1);
        if (part.empty()) continue;
        // Preserve explicit newlines inside multiline equations
        if (part.find('\n') != std::string::npos)
        {
            if (!out.empty() && out.back() != '\n') out.push_back('\n');
            out += part;
            if (!out.empty() && out.back() != '\n') out.push_back('\n');
        }
        else
        {
            out += part;
        }
    }
    return out;
}

std::string clean_math_output(const std::string &raw, bool keep_newlines)
{
    if (!keep_newlines)
        return trim_whitespace(collapse_whitespace(raw));

    std::string out;
    size_t pos = 0;
    while (pos < raw.size())
    {
        size_t nl = raw.find('\n', pos);
        std::string line = (nl == std::string::npos) ? raw.substr(pos) : raw.substr(pos, nl - pos);
        line = trim_whitespace(collapse_whitespace(line));
        if (!line.empty())
        {
            if (!out.empty()) out.push_back('\n');
            out += line;
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return out;
}

std::string format_latex_impl(const std::string &s, int depth)
{
    if (depth > 16) return s;
    std::string out;
    size_t pos = 0;
    while (pos < s.size())
    {
        char c = s[pos];
        if (c == '{' || c == '}')
        {
            pos++;
            continue;
        }
        if (c == '~')
        {
            out.push_back(' ');
            pos++;
            continue;
        }
        if (c == '&')
        {
            out += "  ";
            pos++;
            continue;
        }
        if (c == '^' || c == '_')
        {
            pos++;
            std::string raw_arg = read_latex_group(s, pos);
            std::string arg = trim_whitespace(format_latex_impl(raw_arg, depth + 1));
            std::string uni;
            if (c == '^' && to_unicode_superscript(arg, uni))
                out += uni;
            else if (c == '_' && to_unicode_subscript(arg, uni))
                out += uni;
            else if (!arg.empty())
            {
                out.push_back(c);
                if (is_simple_math_atom(arg)) out += arg;
                else { out.push_back('('); out += arg; out.push_back(')'); }
            }
            continue;
        }
        if (c == '\\')
        {
            pos++;
            if (pos >= s.size()) break;
            char nc = s[pos];
            // Single-character escapes
            if (!((nc >= 'a' && nc <= 'z') || (nc >= 'A' && nc <= 'Z')))
            {
                pos++;
                if (nc == ',' || nc == ';' || nc == ':' || nc == ' ') out.push_back(' ');
                else if (nc == '!') {} // thin negative space
                else if (nc == '\\') out += ";  ";
                else if (nc == '{' || nc == '}' || nc == '%' || nc == '$' || nc == '#') out.push_back(nc);
                else if (nc == '|') out += "‖";
                continue;
            }
            size_t cmd_start = pos;
            while (pos < s.size() && ((s[pos] >= 'a' && s[pos] <= 'z') || (s[pos] >= 'A' && s[pos] <= 'Z')))
                pos++;
            std::string cmd = s.substr(cmd_start, pos - cmd_start);

            // Formatting/layout directives to ignore
            if (cmd == "displaystyle" || cmd == "textstyle" || cmd == "scriptstyle" ||
                cmd == "scriptscriptstyle" || cmd == "limits" || cmd == "nolimits" ||
                cmd == "left" || cmd == "right" || cmd == "big" || cmd == "Big" ||
                cmd == "bigg" || cmd == "Bigg" || cmd == "bigl" || cmd == "bigr" ||
                cmd == "Bigl" || cmd == "Bigr" || cmd == "middle" || cmd == "nonumber" ||
                cmd == "notag" || cmd == "rm" || cmd == "bf" || cmd == "it" || cmd == "cal")
            {
                continue;
            }
            if (cmd == "quad" || cmd == "qquad" || cmd == "enspace" || cmd == "thinspace")
            {
                out.push_back(' ');
                continue;
            }
            if (cmd == "begin" || cmd == "end")
            {
                std::string env = read_latex_group(s, pos);
                if (cmd == "begin" && (env == "pmatrix" || env == "bmatrix" || env == "cases"))
                    out += "[ ";
                else if (cmd == "end" && (env == "pmatrix" || env == "bmatrix" || env == "cases"))
                    out += " ]";
                continue;
            }
            if (cmd == "frac" || cmd == "dfrac" || cmd == "tfrac" || cmd == "cfrac")
            {
                std::string num = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                std::string den = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                if (is_simple_math_atom(num)) out += num;
                else out += "(" + num + ")";
                out.push_back('/');
                if (is_simple_math_atom(den)) out += den;
                else out += "(" + den + ")";
                continue;
            }
            if (cmd == "binom" || cmd == "dbinom" || cmd == "tbinom")
            {
                std::string a = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                std::string b = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                out += "C(" + a + ", " + b + ")";
                continue;
            }
            if (cmd == "sqrt")
            {
                std::string root;
                while (pos < s.size() && s[pos] == ' ') pos++;
                if (pos < s.size() && s[pos] == '[')
                {
                    pos++;
                    size_t rs = pos;
                    while (pos < s.size() && s[pos] != ']') pos++;
                    root = trim_whitespace(format_latex_impl(s.substr(rs, pos - rs), depth + 1));
                    if (pos < s.size() && s[pos] == ']') pos++;
                }
                std::string arg = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                std::string rsup;
                if (!root.empty())
                {
                    if (to_unicode_superscript(root, rsup)) out += rsup;
                    else out += root;
                }
                out += "√";
                if (is_simple_math_atom(arg)) out += arg;
                else out += "(" + arg + ")";
                continue;
            }
            if (cmd == "mathbb")
            {
                std::string arg = trim_whitespace(read_latex_group(s, pos));
                if (arg == "R") out += "ℝ";
                else if (arg == "N") out += "ℕ";
                else if (arg == "Z") out += "ℤ";
                else if (arg == "Q") out += "ℚ";
                else if (arg == "C") out += "ℂ";
                else out += format_latex_impl(arg, depth + 1);
                continue;
            }
            if (cmd == "text" || cmd == "textrm" || cmd == "textbf" || cmd == "textit" ||
                cmd == "mathrm" || cmd == "mathbf" || cmd == "mathit" || cmd == "mathsf" ||
                cmd == "mathtt" || cmd == "mathcal" || cmd == "mathfrak" || cmd == "boldsymbol" ||
                cmd == "operatorname" || cmd == "mbox" || cmd == "hbox" ||
                cmd == "overline" || cmd == "bar" || cmd == "hat" || cmd == "vec" ||
                cmd == "tilde" || cmd == "dot" || cmd == "ddot" || cmd == "widehat" || cmd == "widetilde")
            {
                std::string arg = trim_whitespace(format_latex_impl(read_latex_group(s, pos), depth + 1));
                out += arg;
                if (cmd == "hat") out += "^";
                else if (cmd == "vec") out += "→";
                continue;
            }
            if (cmd == "color" || cmd == "textcolor" || cmd == "hspace" || cmd == "phantom")
            {
                read_latex_group(s, pos); // skip color/space arg
                if (cmd == "textcolor")
                    out += format_latex_impl(read_latex_group(s, pos), depth + 1);
                continue;
            }

            std::string sym = latex_symbol_lookup(cmd);
            if (!sym.empty())
            {
                // Pad word-like functions slightly if glued to preceding alphanumeric
                bool is_word_fn = (sym[0] >= 'a' && sym[0] <= 'z');
                if (is_word_fn && !out.empty() && ((out.back() >= 'a' && out.back() <= 'z') ||
                                                   (out.back() >= 'A' && out.back() <= 'Z') ||
                                                   (out.back() >= '0' && out.back() <= '9')))
                    out.push_back(' ');
                out += sym;
                if (is_word_fn && pos < s.size() && ((s[pos] >= 'a' && s[pos] <= 'z') ||
                                                     (s[pos] >= 'A' && s[pos] <= 'Z')))
                    out.push_back(' ');
            }
            continue;
        }
        out.push_back(c);
        pos++;
    }
    return trim_whitespace(collapse_whitespace(out));
}

struct ParseCtx
{
    std::vector<DocBlock> blocks;
    std::vector<CollapsibleGroup> groups;
    std::map<std::string, ArticleCitation> citations;
    std::set<std::string> seen_images;
    std::set<std::string> seen_cite_ids;
    int next_group_id;
    int ref_mode; // 0=Off, 1=Popups, 2=Full

    explicit ParseCtx(int rm = 1) : next_group_id(1), ref_mode(rm) {}

    void append_run(std::vector<TextRun> &runs, const std::string &txt, int style,
                    const std::string &link_title, const std::string &link_anchor)
    {
        if (txt.empty()) return;
        if (!runs.empty() &&
            runs.back().mathml.empty() &&
            (style & STYLE_CITATION) == 0 &&
            (runs.back().style & STYLE_CITATION) == 0 &&
            runs.back().style == style &&
            runs.back().link_title == link_title &&
            runs.back().link_anchor == link_anchor)
        {
            runs.back().text += txt;
            return;
        }
        TextRun r;
        r.text = txt;
        r.style = style;
        r.link_title = link_title;
        r.link_anchor = link_anchor;
        runs.push_back(r);
    }

    void normalize_runs(std::vector<TextRun> &runs)
    {
        std::vector<TextRun> clean;
        bool prev_ended_space = true;
        for (size_t i = 0; i < runs.size(); i++)
        {
            if (!runs[i].mathml.empty())
            {
                clean.push_back(runs[i]);
                prev_ended_space = false;
                continue;
            }
            std::string t = collapse_whitespace(runs[i].text);
            if (prev_ended_space && !t.empty() && t[0] == ' ')
                t.erase(0, 1);
            if (t.empty()) continue;
            prev_ended_space = (t[t.size() - 1] == ' ');
            runs[i].text = t;
            clean.push_back(runs[i]);
        }
        // Trim trailing whitespace on last text run
        while (!clean.empty() && clean.back().mathml.empty())
        {
            std::string &last = clean.back().text;
            while (!last.empty() && last[last.size() - 1] == ' ')
                last.pop_back();
            if (last.empty())
                clean.pop_back();
            else
                break;
        }
        runs.swap(clean);
    }

    std::string runs_to_plain(const std::vector<TextRun> &runs)
    {
        std::string out;
        for (size_t i = 0; i < runs.size(); i++)
            out += runs[i].text;
        return trim_whitespace(collapse_whitespace(out));
    }

    bool extract_math_tex(xmlNode *root, std::string &out_tex, bool &out_is_display)
    {
        for (xmlNode *cur = root; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");

            if (has_class(cls, "mwe-math-mathml-display") || has_class(cls, "mwe-math-fallback-image-display"))
                out_is_display = true;

            if (tag == "annotation")
            {
                std::string enc = get_attr(cur, "encoding");
                if (enc.find("tex") != std::string::npos || enc.empty())
                {
                    xmlChar *txt = xmlNodeGetContent(cur);
                    if (txt)
                    {
                        out_tex = (const char *)txt;
                        xmlFree(txt);
                        if (!trim_whitespace(out_tex).empty()) return true;
                    }
                }
            }
            if (tag == "math")
            {
                std::string alt = get_attr(cur, "alttext");
                if (!alt.empty())
                {
                    out_tex = alt;
                    if (get_attr(cur, "display") == "block") out_is_display = true;
                    return true;
                }
            }
            if (tag == "img" && (has_class(cls, "mwe-math-fallback-image-inline") ||
                                 has_class(cls, "mwe-math-fallback-image-display")))
            {
                std::string alt = get_attr(cur, "alt");
                if (!alt.empty())
                {
                    out_tex = alt;
                    return true;
                }
            }
            if (cur->children && extract_math_tex(cur->children, out_tex, out_is_display))
                return true;
        }
        return false;
    }

    xmlNode *find_math_node(xmlNode *root)
    {
        for (xmlNode *cur = root; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            if (to_lower_ascii((const char *)cur->name) == "math")
                return cur;
            if (cur->children)
            {
                xmlNode *found = find_math_node(cur->children);
                if (found) return found;
            }
        }
        return NULL;
    }

    std::string dump_xml_node(xmlNode *node)
    {
        if (!node) return "";
        xmlBufferPtr buf = xmlBufferCreate();
        if (!buf) return "";
        xmlNodeDump(buf, node->doc, node, 0, 0);
        std::string out((const char *)xmlBufferContent(buf), xmlBufferLength(buf));
        xmlBufferFree(buf);
        return out;
    }

    bool is_explicit_display_math(xmlNode *el, xmlNode *mn)
    {
        std::string cls = get_attr(el, "class");
        if (has_class(cls, "mwe-math-element-block") ||
            has_class(cls, "mwe-math-mathml-display") ||
            has_class(cls, "mwe-math-fallback-image-display"))
            return true;
        if (mn)
        {
            if (to_lower_ascii(get_attr(mn, "display")) == "block")
                return true;
            std::string mcls = get_attr(mn, "class");
            if (has_class(mcls, "mwe-math-element-block") ||
                has_class(mcls, "mwe-math-mathml-display"))
                return true;
        }
        return false;
    }

    void append_inline_math_runs(xmlNode *el, std::vector<TextRun> &runs, bool math_multiline,
                                 const std::string &link_title, const std::string &link_anchor)
    {
        xmlNode *mn = (to_lower_ascii((const char *)el->name) == "math") ? el : find_math_node(el->children);
        std::string pretty = render_math_element(el, math_multiline);
        if (mn)
        {
            TextRun r;
            r.mathml = dump_xml_node(mn);
            r.text = pretty;
            r.style = STYLE_MATH;
            if (!link_title.empty() || !link_anchor.empty())
            {
                r.style |= STYLE_LINK;
                r.link_title = link_title;
                r.link_anchor = link_anchor;
            }
            if (!r.mathml.empty())
            {
                runs.push_back(r);
                return;
            }
        }
        if (!pretty.empty())
            append_run(runs, pretty, STYLE_MATH, link_title, link_anchor);
    }

    std::string render_math_element(xmlNode *el, bool multiline)
    {
        std::string tex;
        bool is_disp = false;
        if (extract_math_tex(el, tex, is_disp) && !trim_whitespace(tex).empty())
        {
            std::string formatted = format_latex_math(tex);
            if (!formatted.empty())
                return clean_math_output(formatted, multiline);
        }
        // Native MathML fallback (modern Wikipedia outputs pure MathML without <annotation> or <img>)
        std::string mml = render_mathml_node(el, multiline, 0);
        return clean_math_output(mml, multiline);
    }

    void extract_inline(xmlNode *node, std::vector<TextRun> &runs, int style,
                        const std::string &link_title, const std::string &link_anchor,
                        bool math_multiline = false)
    {
        for (xmlNode *cur = node; cur != NULL; cur = cur->next)
        {
            if (cur->type == XML_TEXT_NODE)
            {
                if (cur->content)
                    append_run(runs, (const char *)cur->content, style, link_title, link_anchor);
                continue;
            }
            if (cur->type != XML_ELEMENT_NODE)
                continue;

            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");

            if (tag == "script" || tag == "style" || tag == "noscript" ||
                tag == "audio" || tag == "video" ||
                tag == "button" || tag == "input")
                continue;

            if (tag == "svg")
            {
                // If an inline SVG carries accessible text (e.g. <title> or aria-label), surface it
                std::string aria = get_attr(cur, "aria-label");
                if (!aria.empty() && aria.size() < 200)
                {
                    std::string pretty = format_latex_math(aria);
                    if (!pretty.empty())
                        append_run(runs, " " + pretty + " ", STYLE_MATH, "", "");
                }
                continue;
            }

            if (has_any_skip_class(cls))
                continue;

            // Wikipedia MathML/LaTeX element: handles BOTH <span class="mwe-math-element">
            // and modern direct <math class="mwe-math-element ...">!
            if (has_class(cls, "mwe-math-element") || tag == "math")
            {
                append_inline_math_runs(cur, runs, math_multiline, link_title, link_anchor);
                continue;
            }
            if (has_class(cls, "mwe-math-mathml-a11y"))
                continue;

            // Citation superscripts like [1], [2] vs maintenance tags like [citation needed]
            if (tag == "sup" && (has_class(cls, "noprint") || has_class(cls, "Inline-Template")))
                continue;

            if (tag == "sup" && has_class(cls, "reference"))
            {
                if (ref_mode <= 0)
                    continue;

                // Locate <a href="#cite_note-..."> inside <sup class="reference">
                std::string cite_anchor;
                std::string label;
                for (xmlNode *a = cur->children; a != NULL; a = a->next)
                {
                    if (a->type == XML_ELEMENT_NODE && to_lower_ascii((const char *)a->name) == "a")
                    {
                        std::string href = get_attr(a, "href");
                        if (!href.empty() && href[0] == '#')
                            cite_anchor = url_decode(href.substr(1));
                        xmlChar *at = xmlNodeGetContent(a);
                        if (at)
                        {
                            label = trim_whitespace(collapse_whitespace((const char *)at));
                            xmlFree(at);
                        }
                        break;
                    }
                }
                if (label.empty())
                {
                    xmlChar *st = xmlNodeGetContent(cur);
                    if (st)
                    {
                        label = trim_whitespace(collapse_whitespace((const char *)st));
                        xmlFree(st);
                    }
                }
                if (!label.empty() && !cite_anchor.empty())
                {
                    if (label[0] != '[')
                        label = "[" + label + "]";
                    TextRun cr;
                    cr.text = label;
                    cr.style = STYLE_CITATION;
                    cr.link_anchor = cite_anchor;
                    runs.push_back(cr);
                }
                continue;
            }

            // Convert simple HTML <sup> / <sub> (e.g. mc<sup>2</sup>, H<sub>2</sub>O) to crisp Unicode
            if ((tag == "sup" || tag == "sub") && link_title.empty())
            {
                std::vector<TextRun> subruns;
                extract_inline(cur->children, subruns, style, "", "");
                normalize_runs(subruns);
                std::string plain = runs_to_plain(subruns);
                std::string uni;
                if (tag == "sup" && to_unicode_superscript(plain, uni))
                {
                    append_run(runs, uni, STYLE_MATH, "", "");
                    continue;
                }
                if (tag == "sub" && to_unicode_subscript(plain, uni))
                {
                    append_run(runs, uni, STYLE_MATH, "", "");
                    continue;
                }
            }

            if (tag == "br")
            {
                append_run(runs, " ", style, link_title, link_anchor);
                continue;
            }

            if (tag == "img")
            {
                if (has_class(cls, "mwe-math-fallback-image-inline") ||
                    has_class(cls, "mwe-math-fallback-image-display"))
                {
                    std::string alt = get_attr(cur, "alt");
                    std::string pretty = format_latex_math(alt);
                    if (!pretty.empty())
                        append_run(runs, " " + pretty + " ", STYLE_MATH, "", "");
                }
                continue;
            }

            int next_style = style;
            std::string next_title = link_title;
            std::string next_anchor = link_anchor;

            if (has_class(cls, "texhtml"))
                next_style |= STYLE_MATH;
            else if (tag == "b" || tag == "strong")
                next_style |= STYLE_BOLD;
            else if (tag == "i" || tag == "em" || tag == "cite")
                next_style |= STYLE_ITALIC;
            else if (tag == "code" || tag == "tt" || tag == "kbd" || tag == "samp")
                next_style |= STYLE_MONO;
            else if (tag == "a")
            {
                std::string href = get_attr(cur, "href");
                if (!has_class(cls, "new") && !has_class(cls, "external") && !href.empty())
                {
                    if (href.compare(0, 6, "/wiki/") == 0)
                    {
                        std::string rest = href.substr(6);
                        std::string anc;
                        size_t hash = rest.find('#');
                        if (hash != std::string::npos)
                        {
                            anc = url_decode(rest.substr(hash + 1));
                            rest = rest.substr(0, hash);
                        }
                        std::string decoded = normalize_wiki_title(url_decode(rest));
                        if (!decoded.empty() && !is_non_article_namespace(decoded))
                        {
                            next_style |= STYLE_LINK;
                            next_title = decoded;
                            next_anchor = anc;
                        }
                    }
                    else if (href[0] == '#' && href.size() > 1)
                    {
                        std::string anc = url_decode(href.substr(1));
                        if (anc.compare(0, 9, "cite_note") != 0 && anc.compare(0, 8, "cite_ref") != 0)
                        {
                            next_style |= STYLE_LINK;
                            next_title = "";
                            next_anchor = anc;
                        }
                    }
                }
            }

            extract_inline(cur->children, runs, next_style, next_title, next_anchor);
        }
    }

    bool find_first_image(xmlNode *root, std::string &out_url, std::string &out_alt)
    {
        for (xmlNode *cur = root; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");
            if (has_any_skip_class(cls) || has_class(cls, "noviewer"))
                continue;
            if (tag == "img")
            {
                std::string src = get_attr(cur, "src");
                int w = atoi(get_attr(cur, "width").c_str());
                int h = atoi(get_attr(cur, "height").c_str());
                std::string norm = wiki_normalize_image_url(src, 500);
                if (is_useful_image_url(norm, w, h))
                {
                    out_url = norm;
                    out_alt = get_attr(cur, "alt");
                    return true;
                }
            }
            if (cur->children && find_first_image(cur->children, out_url, out_alt))
                return true;
        }
        return false;
    }

    void emit_image(const std::string &url, const std::string &caption)
    {
        if (url.empty() || seen_images.count(url))
            return;
        seen_images.insert(url);
        DocBlock b;
        b.type = BLOCK_IMAGE;
        b.image_url = url;
        b.caption = trim_whitespace(collapse_whitespace(caption));
        blocks.push_back(b);
    }

    void handle_figure_or_thumb(xmlNode *el)
    {
        std::string url, alt;
        if (!find_first_image(el->children, url, alt))
            return;

        std::string caption;
        // Look for figcaption or .thumbcaption
        std::vector<xmlNode *> stack;
        stack.push_back(el->children);
        while (!stack.empty())
        {
            xmlNode *n = stack.back();
            stack.pop_back();
            for (xmlNode *cur = n; cur != NULL; cur = cur->next)
            {
                if (cur->type != XML_ELEMENT_NODE) continue;
                std::string tag = to_lower_ascii((const char *)cur->name);
                std::string cls = get_attr(cur, "class");
                if (tag == "figcaption" || has_class(cls, "thumbcaption"))
                {
                    std::vector<TextRun> cruns;
                    extract_inline(cur->children, cruns, STYLE_REGULAR, "", "");
                    normalize_runs(cruns);
                    caption = runs_to_plain(cruns);
                    break;
                }
                if (cur->children)
                    stack.push_back(cur->children);
            }
            if (!caption.empty()) break;
        }

        if (caption.empty())
            caption = alt;
        emit_image(url, caption);
    }

    void collect_table_rows(xmlNode *table, std::vector<xmlNode *> &rows, std::string &out_caption)
    {
        for (xmlNode *c = table->children; c != NULL; c = c->next)
        {
            if (c->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)c->name);
            if (tag == "caption" && out_caption.empty())
            {
                std::vector<TextRun> cruns;
                extract_inline(c->children, cruns, STYLE_BOLD, "", "");
                normalize_runs(cruns);
                out_caption = runs_to_plain(cruns);
            }
            else if (tag == "tr")
            {
                rows.push_back(c);
            }
            else if (tag == "tbody" || tag == "thead" || tag == "tfoot")
            {
                for (xmlNode *tr = c->children; tr != NULL; tr = tr->next)
                {
                    if (tr->type == XML_ELEMENT_NODE &&
                        to_lower_ascii((const char *)tr->name) == "tr")
                        rows.push_back(tr);
                }
            }
        }
    }

    void handle_infobox(xmlNode *table)
    {
        // Emit first infobox image if present
        std::string img_url, img_alt;
        if (find_first_image(table->children, img_url, img_alt))
        {
            emit_image(img_url, img_alt);
        }

        std::vector<xmlNode *> rows;
        std::string caption;
        collect_table_rows(table, rows, caption);

        int gid = next_group_id++;
        std::vector<DocBlock> ib_blocks;
        std::string ib_title = caption;
        int row_count = 0;
        const int MAX_INFOBOX_ROWS = 100;

        for (size_t i = 0; i < rows.size() && row_count < MAX_INFOBOX_ROWS; i++)
        {
            xmlNode *tr = rows[i];
            std::string tr_cls = get_attr(tr, "class");
            if (has_any_skip_class(tr_cls)) continue;

            xmlNode *th = NULL;
            xmlNode *td = NULL;
            int cell_count = 0;
            for (xmlNode *cell = tr->children; cell != NULL; cell = cell->next)
            {
                if (cell->type != XML_ELEMENT_NODE) continue;
                std::string ctag = to_lower_ascii((const char *)cell->name);
                if (ctag == "th") { if (!th) th = cell; cell_count++; }
                else if (ctag == "td") { if (!td) td = cell; cell_count++; }
            }

            if (th && td)
            {
                std::vector<TextRun> kruns, vruns;
                extract_inline(th->children, kruns, STYLE_BOLD, "", "");
                extract_inline(td->children, vruns, STYLE_REGULAR, "", "");
                normalize_runs(kruns);
                normalize_runs(vruns);
                std::string key = runs_to_plain(kruns);
                std::string val = runs_to_plain(vruns);
                if (!key.empty() && !val.empty() && val.size() < 400)
                {
                    DocBlock b;
                    b.type = BLOCK_INFOBOX_ROW;
                    b.group_id = gid;
                    b.row_in_group = row_count++;
                    b.label = key;
                    b.runs = vruns;
                    ib_blocks.push_back(b);
                }
            }
            else if (th && !td && cell_count == 1)
            {
                std::vector<TextRun> truns;
                extract_inline(th->children, truns, STYLE_BOLD, "", "");
                normalize_runs(truns);
                std::string txt = runs_to_plain(truns);
                if (!txt.empty() && txt.size() < 120)
                {
                    if (row_count == 0 && ib_title.empty())
                    {
                        ib_title = txt;
                    }
                    else
                    {
                        DocBlock b;
                        b.type = BLOCK_INFOBOX_SUBHEADER;
                        b.group_id = gid;
                        b.row_in_group = row_count++;
                        b.runs = truns;
                        ib_blocks.push_back(b);
                    }
                }
            }
        }

        if (row_count == 0)
            return;

        CollapsibleGroup grp;
        grp.id = gid;
        grp.title = ib_title.empty() ? "Summary" : ib_title;
        grp.is_infobox = true;
        grp.total_rows = row_count;
        grp.preview_rows = 8;
        groups.push_back(grp);

        DocBlock tb;
        tb.type = BLOCK_INFOBOX_TITLE;
        tb.group_id = gid;
        tb.row_in_group = -1;
        append_run(tb.runs, grp.title, STYLE_BOLD, "", "");
        blocks.push_back(tb);

        for (size_t i = 0; i < ib_blocks.size(); i++)
            blocks.push_back(ib_blocks[i]);
    }

    void handle_table(xmlNode *table)
    {
        std::string cls = get_attr(table, "class");
        if (has_any_skip_class(cls) || has_class(cls, "toc") ||
            has_class(cls, "metadata") || cls.find("box-") != std::string::npos)
            return;

        if (cls.find("infobox") != std::string::npos || cls.find("vcard") != std::string::npos)
        {
            handle_infobox(table);
            return;
        }

        std::vector<xmlNode *> rows;
        std::string caption;
        collect_table_rows(table, rows, caption);
        if (rows.empty())
            return;

        int gid = next_group_id++;
        std::vector<DocBlock> tbl_blocks;
        int row_count = 0;
        const int MAX_TABLE_ROWS = 120;

        for (size_t i = 0; i < rows.size() && row_count < MAX_TABLE_ROWS; i++)
        {
            xmlNode *tr = rows[i];
            std::string tr_cls = get_attr(tr, "class");
            if (has_any_skip_class(tr_cls)) continue;

            DocBlock b;
            b.type = BLOCK_TABLE_ROW;
            b.group_id = gid;

            int non_empty_cells = 0;
            for (xmlNode *cell = tr->children; cell != NULL; cell = cell->next)
            {
                if (cell->type != XML_ELEMENT_NODE) continue;
                std::string ctag = to_lower_ascii((const char *)cell->name);
                if (ctag != "th" && ctag != "td") continue;

                TableCell tc;
                tc.is_header = (ctag == "th");
                extract_inline(cell->children, tc.runs, tc.is_header ? STYLE_BOLD : STYLE_REGULAR, "", "");
                normalize_runs(tc.runs);
                if (!tc.runs.empty()) non_empty_cells++;
                b.cells.push_back(tc);
            }

            if (non_empty_cells > 0)
            {
                // Populate fallback flattened runs as well (used for ultra-wide tables or plain-text search)
                for (size_t c = 0; c < b.cells.size(); c++)
                {
                    if (b.cells[c].runs.empty()) continue;
                    if (!b.runs.empty())
                        append_run(b.runs, "  |  ", STYLE_REGULAR, "", "");
                    for (size_t r = 0; r < b.cells[c].runs.size(); r++)
                        b.runs.push_back(b.cells[c].runs[r]);
                }
                b.row_in_group = row_count++;
                tbl_blocks.push_back(b);
            }
        }

        if (row_count == 0)
            return;

        CollapsibleGroup grp;
        grp.id = gid;
        grp.title = caption.empty() ? "Table" : caption;
        grp.is_infobox = false;
        grp.total_rows = row_count;
        grp.preview_rows = 10;
        groups.push_back(grp);

        if (!caption.empty())
        {
            DocBlock tb;
            tb.type = BLOCK_TABLE_TITLE;
            tb.group_id = gid;
            tb.row_in_group = -1;
            append_run(tb.runs, caption, STYLE_BOLD, "", "");
            blocks.push_back(tb);
        }

        for (size_t i = 0; i < tbl_blocks.size(); i++)
            blocks.push_back(tbl_blocks[i]);
    }

    std::string find_heading_anchor(xmlNode *hnode)
    {
        std::string id = get_attr(hnode, "id");
        if (!id.empty()) return id;
        for (xmlNode *c = hnode->children; c != NULL; c = c->next)
        {
            if (c->type != XML_ELEMENT_NODE) continue;
            std::string cid = get_attr(c, "id");
            if (!cid.empty()) return cid;
        }
        return "";
    }

    void handle_list(xmlNode *list_node, bool ordered, int depth)
    {
        int index = 1;
        for (xmlNode *cur = list_node->children; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            if (tag != "li") continue;

            // Collect inline content of this <li> excluding nested <ul>/<ol>
            std::vector<TextRun> runs;
            std::vector<xmlNode *> nested_lists;
            for (xmlNode *ch = cur->children; ch != NULL; ch = ch->next)
            {
                if (ch->type == XML_ELEMENT_NODE)
                {
                    std::string ctag = to_lower_ascii((const char *)ch->name);
                    if (ctag == "ul" || ctag == "ol")
                    {
                        nested_lists.push_back(ch);
                        continue;
                    }
                }
                if (ch->type == XML_TEXT_NODE && ch->content)
                {
                    append_run(runs, (const char *)ch->content, STYLE_REGULAR, "", "");
                }
                else if (ch->type == XML_ELEMENT_NODE)
                {
                    // Walk single child element via temporary single-node logic
                    xmlNode *saved_next = ch->next;
                    ch->next = NULL;
                    extract_inline(ch, runs, STYLE_REGULAR, "", "");
                    ch->next = saved_next;
                }
            }
            normalize_runs(runs);
            if (!runs.empty())
            {
                DocBlock b;
                b.type = BLOCK_LIST_ITEM;
                b.level = std::min(depth, 3);
                if (ordered)
                {
                    char num[16];
                    snprintf(num, sizeof(num), "%d. ", index);
                    b.bullet = num;
                }
                else
                {
                    b.bullet = "\xE2\x80\xA2 "; // UTF-8 bullet •
                }
                b.runs = runs;
                blocks.push_back(b);
            }
            index++;

            for (size_t i = 0; i < nested_lists.size(); i++)
            {
                bool sub_ord = (to_lower_ascii((const char *)nested_lists[i]->name) == "ol");
                handle_list(nested_lists[i], sub_ord, depth + 1);
            }
        }
    }

    void harvest_reference_items(xmlNode *node, std::vector<DocBlock> &ref_blocks, int &ref_num)
    {
        for (xmlNode *cur = node; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            if (tag == "li")
            {
                std::string id = get_attr(cur, "id");
                std::string dec_id = url_decode(id);
                std::string key = !dec_id.empty() ? dec_id : id;

                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_REGULAR, "", "");
                normalize_runs(runs);
                std::string plain = runs_to_plain(runs);
                if (plain.empty()) continue;

                // Record citation in article map (always, so inline popups work in Popups & Full modes)
                if (!key.empty())
                {
                    ArticleCitation cit;
                    cit.id = key;
                    cit.text = plain;
                    for (size_t r = 0; r < runs.size(); r++)
                    {
                        if (!runs[r].link_title.empty())
                        {
                            cit.link_title = runs[r].link_title;
                            cit.link_label = trim_whitespace(runs[r].text);
                            break;
                        }
                    }
                    citations[key] = cit;
                    if (!id.empty() && id != key)
                        citations[id] = cit;
                }

                if (ref_mode >= 2 && ref_num <= 120 && (key.empty() || !seen_cite_ids.count(key)))
                {
                    if (!key.empty()) seen_cite_ids.insert(key);
                    DocBlock b;
                    b.type = BLOCK_LIST_ITEM;
                    b.level = 0;
                    b.anchor = key;
                    char num[16];
                    snprintf(num, sizeof(num), "%d. ", ref_num);
                    b.bullet = num;
                    b.runs.swap(runs);
                    ref_blocks.push_back(b);
                    ref_num++;
                }
                continue;
            }
            if (cur->children)
                harvest_reference_items(cur->children, ref_blocks, ref_num);
        }
    }

    void handle_references_container(xmlNode *cur)
    {
        std::vector<DocBlock> ref_blocks;
        int ref_num = 1;
        harvest_reference_items(cur->children, ref_blocks, ref_num);

        if (ref_mode >= 2)
        {
            for (size_t i = 0; i < ref_blocks.size(); i++)
                blocks.push_back(ref_blocks[i]);
        }
        else if (ref_mode == 1)
        {
            DocBlock b;
            b.type = BLOCK_NOTE;
            append_run(b.runs, "[Tap inline citations [1] for footnotes — full list available in Settings]",
                       STYLE_ITALIC, "", "");
            blocks.push_back(b);
        }
        else
        {
            DocBlock b;
            b.type = BLOCK_NOTE;
            append_run(b.runs, "[References hidden — enable in Settings]", STYLE_ITALIC, "", "");
            blocks.push_back(b);
        }
    }

    void walk_blocks(xmlNode *node)
    {
        for (xmlNode *cur = node; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;

            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");

            if (tag == "script" || tag == "style" || tag == "noscript" ||
                tag == "svg" || tag == "audio" || tag == "video" ||
                tag == "form" || tag == "input" || tag == "button")
                continue;

            if (has_any_skip_class(cls))
                continue;

            // References / footnotes container: always harvest citation map for popups;
            // render full list only when ref_mode == 2 (Full)
            if (has_class(cls, "reflist") || has_class(cls, "mw-references-wrap") ||
                has_class(cls, "refbegin") || (tag == "ol" && has_class(cls, "references")))
            {
                handle_references_container(cur);
                continue;
            }

            if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5")
            {
                int lvl = tag[1] - '1';
                if (lvl < 1) lvl = 1;
                if (lvl > 4) lvl = 4;
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_BOLD, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_HEADING;
                    b.level = lvl;
                    b.anchor = find_heading_anchor(cur);
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "figure" || has_class(cls, "thumb") || has_class(cls, "tmulti"))
            {
                handle_figure_or_thumb(cur);
                continue;
            }

            if (tag == "table")
            {
                handle_table(cur);
                continue;
            }

            if (tag == "p")
            {
                // Split out explicit display-mode <math> elements (e.g. display="block") into
                // centered BLOCK_MATH; all inline <math> stays inline and renders with the exact
                // same 2D MathML engine!
                std::vector<TextRun> pending_runs;
                auto flush_para = [&]() {
                    normalize_runs(pending_runs);
                    if (!pending_runs.empty())
                    {
                        // If a standalone paragraph contains only a single math formula, center it as BLOCK_MATH
                        bool only_single_math = (pending_runs.size() == 1 && !pending_runs[0].mathml.empty());
                        if (only_single_math)
                        {
                            DocBlock mb;
                            mb.type = BLOCK_MATH;
                            mb.mathml = pending_runs[0].mathml;
                            if (!pending_runs[0].text.empty())
                                append_run(mb.runs, pending_runs[0].text, STYLE_MATH, "", "");
                            blocks.push_back(mb);
                        }
                        else
                        {
                            DocBlock b;
                            b.type = BLOCK_PARAGRAPH;
                            b.runs.swap(pending_runs);
                            blocks.push_back(b);
                        }
                    }
                    pending_runs.clear();
                };

                for (xmlNode *ch = cur->children; ch != NULL; ch = ch->next)
                {
                    if (ch->type == XML_ELEMENT_NODE)
                    {
                        std::string ctag = to_lower_ascii((const char *)ch->name);
                        std::string ccls = get_attr(ch, "class");
                        if (ctag == "math" || has_class(ccls, "mwe-math-element"))
                        {
                            xmlNode *mn = (ctag == "math") ? ch : find_math_node(ch->children);
                            if (mn && is_explicit_display_math(ch, mn))
                            {
                                flush_para();
                                DocBlock mb;
                                mb.type = BLOCK_MATH;
                                mb.mathml = dump_xml_node(mn);
                                std::string fallback = render_math_element(ch, true);
                                if (!fallback.empty())
                                    append_run(mb.runs, fallback, STYLE_MATH, "", "");
                                blocks.push_back(mb);
                                continue;
                            }
                        }
                    }
                    xmlNode *saved_next = ch->next;
                    ch->next = NULL;
                    extract_inline(ch, pending_runs, STYLE_REGULAR, "", "");
                    ch->next = saved_next;
                }
                flush_para();
                continue;
            }

            if (tag == "ul" || tag == "ol")
            {
                handle_list(cur, tag == "ol", 0);
                continue;
            }

            if (tag == "dl")
            {
                for (xmlNode *ch = cur->children; ch != NULL; ch = ch->next)
                {
                    if (ch->type != XML_ELEMENT_NODE) continue;
                    std::string ctag = to_lower_ascii((const char *)ch->name);
                    if (ctag == "dt" || ctag == "dd")
                    {
                        // First check if this <dd> is a display math equation (keep newlines for matrices/systems!)
                        std::vector<TextRun> runs;
                        extract_inline(ch->children, runs,
                                       ctag == "dt" ? STYLE_BOLD : STYLE_REGULAR, "", "", ctag == "dd");
                        bool only_math = (ctag == "dd") && !runs.empty();
                        bool saw_math = false;
                        for (size_t r = 0; r < runs.size(); r++)
                        {
                            if ((runs[r].style & STYLE_MATH) != 0)
                            {
                                saw_math = true;
                                continue;
                            }
                            std::string t = trim_whitespace(runs[r].text);
                            if (!t.empty() && t != "." && t != "," && t != ";" && t != ":")
                            {
                                only_math = false;
                                break;
                            }
                        }
                        if (!saw_math) only_math = false;

                        if (only_math)
                        {
                            xmlNode *mn = find_math_node(ch->children);
                            std::string combined;
                            for (size_t r = 0; r < runs.size(); r++)
                            {
                                std::string t = clean_math_output(runs[r].text, true);
                                if (!t.empty())
                                {
                                    if (!combined.empty()) combined += " ";
                                    combined += t;
                                }
                            }
                            if (mn || !combined.empty())
                            {
                                DocBlock b;
                                b.type = BLOCK_MATH;
                                if (mn) b.mathml = dump_xml_node(mn);
                                if (!combined.empty())
                                    append_run(b.runs, combined, STYLE_MATH, "", "");
                                blocks.push_back(b);
                            }
                        }
                        else
                        {
                            normalize_runs(runs);
                            if (!runs.empty())
                            {
                                DocBlock b;
                                b.type = (ctag == "dd") ? BLOCK_LIST_ITEM : BLOCK_PARAGRAPH;
                                b.level = (ctag == "dd") ? 1 : 0;
                                b.runs = runs;
                                blocks.push_back(b);
                            }
                        }
                    }
                }
                continue;
            }

            if (tag == "blockquote")
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_ITALIC, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_QUOTE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "pre")
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_MONO, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_PRE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "div" && (has_class(cls, "hatnote") || has_class(cls, "dablink")))
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_ITALIC, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_NOTE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "math" || has_class(cls, "mwe-math-element"))
            {
                xmlNode *mn = (tag == "math") ? cur : find_math_node(cur->children);
                std::string pretty = render_math_element(cur, true);
                if (mn || !pretty.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_MATH;
                    if (mn) b.mathml = dump_xml_node(mn);
                    if (!pretty.empty())
                        append_run(b.runs, pretty, STYLE_MATH, "", "");
                    blocks.push_back(b);
                }
                continue;
            }

            // Default container (div, section, span, main, body, html, etc.): recurse
            if (cur->children)
                walk_blocks(cur->children);
        }
    }
};
} // namespace

std::string format_latex_math(const std::string &latex)
{
    return format_latex_impl(latex, 0);
}

void parse_wikipedia_article(const WikiArticleRaw &raw, ParsedArticle &out, int ref_mode)
{
    out = ParsedArticle();
    out.lang = raw.lang;
    out.title = raw.title;
    out.display_title = raw.display_title.empty() ? raw.title : raw.display_title;
    out.sections = raw.sections;
    out.langlinks = raw.langlinks;

    if (raw.html.empty())
        return;

    std::string wrapped = "<html><head><meta charset=\"UTF-8\"></head><body>" + raw.html + "</body></html>";
    htmlDocPtr doc = htmlReadMemory(wrapped.c_str(), (int)wrapped.size(), "https://wikipedia.org/", "UTF-8",
                                    HTML_PARSE_RECOVER | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
    if (!doc)
        return;

    xmlNode *root = xmlDocGetRootElement(doc);
    ParseCtx ctx(ref_mode);
    if (root)
        ctx.walk_blocks(root);

    xmlFreeDoc(doc);
    out.blocks.swap(ctx.blocks);
    out.groups.swap(ctx.groups);
    out.citations.swap(ctx.citations);
}
