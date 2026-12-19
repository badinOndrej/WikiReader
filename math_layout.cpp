#include "math_layout.h"
#include "utils.h"

#include <libxml/HTMLparser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace
{
ifont *open_f3(const char *p1, const char *p2, const char *p3, int sz)
{
    int s = std::max(10, sz);
    ifont *f = OpenFont(p1, s, 1);
    if (!f && p2) f = OpenFont(p2, s, 1);
    if (!f && p3) f = OpenFont(p3, s, 1);
    return f;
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

std::string get_xml_attr(xmlNode *node, const char *name)
{
    if (!node) return "";
    xmlChar *v = xmlGetProp(node, (const xmlChar *)name);
    if (!v) return "";
    std::string out((const char *)v);
    xmlFree(v);
    return out;
}

std::vector<xmlNode *> elem_children(xmlNode *node)
{
    std::vector<xmlNode *> ch;
    for (xmlNode *c = node ? node->children : NULL; c != NULL; c = c->next)
    {
        if (c->type == XML_ELEMENT_NODE)
            ch.push_back(c);
    }
    return ch;
}

bool parse_hex_color(const std::string &s, int &out_col)
{
    std::string t = trim_whitespace(s);
    if (t.empty()) return false;
    if (t[0] == '#')
    {
        std::string hex = t.substr(1);
        if (hex.size() == 6)
        {
            char *endp = NULL;
            unsigned long v = strtoul(hex.c_str(), &endp, 16);
            if (endp && *endp == '\0')
            {
                out_col = (int)(v & 0x00FFFFFF);
                return true;
            }
        }
        else if (hex.size() == 3)
        {
            char exp[7] = {hex[0], hex[0], hex[1], hex[1], hex[2], hex[2], 0};
            char *endp = NULL;
            unsigned long v = strtoul(exp, &endp, 16);
            if (endp && *endp == '\0')
            {
                out_col = (int)(v & 0x00FFFFFF);
                return true;
            }
        }
        return false;
    }
    std::string low = to_lower_ascii(t);
    if (low == "red")    { out_col = 0x00C81E1E; return true; }
    if (low == "blue")   { out_col = 0x001D4E89; return true; }
    if (low == "green")  { out_col = 0x0014803C; return true; }
    if (low == "orange") { out_col = 0x00D96B16; return true; }
    if (low == "purple") { out_col = 0x007A288A; return true; }
    if (low == "gray" || low == "grey") { out_col = 0x00666666; return true; }
    if (low == "black")  { out_col = BLACK; return true; }
    return false;
}

bool is_serif_math_glyphs(const std::string &s)
{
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
        else return false;

        bool ok = (cp < 0x80) ||
                  (cp == 0x00B1 || cp == 0x00B7 || cp == 0x00D7 || cp == 0x00F7) || // ± · × ÷
                  (cp >= 0x0391 && cp <= 0x03C9) ||                                  // Greek Α..ω
                  (cp == 0x2212 || cp == 0x221E || cp == 0x2248 || cp == 0x2260 ||
                   cp == 0x2264 || cp == 0x2265);                                    // − ∞ ≈ ≠ ≤ ≥
        if (!ok) return false;
        i += len;
    }
    return true;
}

bool is_single_lowercase_greek(const std::string &s)
{
    if (s.size() != 2) return false;
    unsigned char c0 = (unsigned char)s[0];
    unsigned char c1 = (unsigned char)s[1];
    if ((c0 & 0xE0) != 0xC0) return false;
    unsigned int cp = ((c0 & 0x1Fu) << 6) | (c1 & 0x3Fu);
    return (cp >= 0x03B1 && cp <= 0x03C9);
}

bool is_big_operator(const std::string &s)
{
    return s == "∑" || s == "∏" || s == "∫" || s == "∬" || s == "∭" ||
           s == "∮" || s == "⋃" || s == "⋂" || s == "⨁" || s == "⨂";
}

bool is_stretchy_delim(const std::string &s)
{
    return s == "(" || s == ")" || s == "[" || s == "]" ||
           s == "{" || s == "}" || s == "|" || s == "‖" ||
           s == "⟨" || s == "⟩";
}

bool is_binary_spaced_op(const std::string &s)
{
    return s == "=" || s == "+" || s == "-" || s == "−" || s == "×" ||
           s == "·" || s == "⋅" || s == "±" || s == "∓" || s == "÷" ||
           s == "≠" || s == "≤" || s == "≥" || s == "≈" || s == "≡" ||
           s == "∼" || s == "→" || s == "←" || s == "↔" || s == "⇒" ||
           s == "⇔" || s == "↦" || s == "∈" || s == "∉" || s == "⊂" ||
           s == "⊆" || s == "∪" || s == "∩" || s == "<" || s == ">";
}

struct MathBox
{
    int w;
    int asc;   // height above math axis (baseline center)
    int desc;  // depth below math axis
    std::vector<MathTextDraw> texts;
    std::vector<MathRectDraw> rects;
    std::vector<MathLineDraw> lines;

    MathBox() : w(0), asc(0), desc(0) {}
    int h() const { return asc + desc; }

    void blit(const MathBox &child, int ox, int oy)
    {
        for (size_t i = 0; i < child.texts.size(); i++)
        {
            MathTextDraw t = child.texts[i];
            t.x += ox;
            t.y += oy;
            texts.push_back(t);
        }
        for (size_t i = 0; i < child.rects.size(); i++)
        {
            MathRectDraw r = child.rects[i];
            r.x += ox;
            r.y += oy;
            rects.push_back(r);
        }
        for (size_t i = 0; i < child.lines.size(); i++)
        {
            MathLineDraw l = child.lines[i];
            l.x1 += ox; l.y1 += oy;
            l.x2 += ox; l.y2 += oy;
            lines.push_back(l);
        }
    }
};

struct MathBuilder
{
    const MathFontSet &mf;
    bool color_mode;
    float sc;

    MathBuilder(const MathFontSet &fonts, bool cm, float scale)
        : mf(fonts), color_mode(cm), sc(scale) {}

    int s(int px) const
    {
        int v = (int)(px * sc + 0.5f);
        return v > 0 ? v : 1;
    }

    int clamp_lvl(int lvl) const
    {
        if (lvl < 0) return 0;
        if (lvl > 2) return 2;
        return lvl;
    }

    ifont *pick_font(const std::string &text, int lvl, bool bold, bool italic, bool big_op) const
    {
        if (big_op && mf.big_sym) return mf.big_sym;
        int l = clamp_lvl(lvl);
        if (!is_serif_math_glyphs(text))
            return mf.sym[l] ? mf.sym[l] : mf.serif_reg[l];
        if (bold && italic) return mf.serif_bi[l] ? mf.serif_bi[l] : mf.serif_bld[l];
        if (bold) return mf.serif_bld[l] ? mf.serif_bld[l] : mf.serif_reg[l];
        if (italic) return mf.serif_ita[l] ? mf.serif_ita[l] : mf.serif_reg[l];
        return mf.serif_reg[l];
    }

    MathBox make_text_box(const std::string &txt, int lvl, bool bold, bool italic,
                          int color, bool big_op = false, int pad_l = 0, int pad_r = 0) const
    {
        MathBox b;
        if (txt.empty()) return b;
        int l = clamp_lvl(lvl);
        ifont *f = pick_font(txt, l, bold, italic, big_op);
        if (!f) return b;

        SetFont(f, BLACK);
        int tw = StringWidth(txt.c_str());
        if (tw < 2) tw = s(6);
        int fh = big_op ? mf.big_h : mf.font_h[l];

        // Math axis sits near vertical center of typical glyph box (~52% down from top)
        b.w = pad_l + tw + pad_r;
        b.asc = (fh * 55) / 100;
        b.desc = fh - b.asc;

        MathTextDraw td;
        td.x = pad_l;
        td.y = -b.asc;
        td.w = tw;
        td.h = fh;
        td.font = f;
        td.color = color_mode ? color : BLACK;
        td.text = txt;
        b.texts.push_back(td);
        return b;
    }

    // Draw a smooth vector stretchy delimiter of exact height (asc + desc)
    MathBox make_stretchy_delim(const std::string &d, int target_asc, int target_desc, int color) const
    {
        MathBox b;
        int col = color_mode ? color : BLACK;
        int pad_v = s(3);
        int top = -target_asc - pad_v;
        int bot = target_desc + pad_v;
        int H = bot - top;
        int thick = std::max(2, s(2));

        if (d == "(" || d == ")")
        {
            int curve_w = std::min(s(14), std::max(s(7), H / 9));
            int pad_x = s(3);
            b.w = curve_w + 2 * pad_x;
            b.asc = target_asc + pad_v;
            b.desc = target_desc + pad_v;

            bool is_left = (d == "(");
            int segs = std::max(10, std::min(28, H / 4));
            double prev_x = 0.0, prev_y = 0.0;
            for (int i = 0; i <= segs; i++)
            {
                double t = (double)i / (double)segs; // 0..1
                double u = 2.0 * t - 1.0;            // -1..1
                // Smooth super-elliptical arc: straighter near middle, curving crisply at tips
                double bend = std::pow(std::fabs(u), 2.4);
                double x = is_left
                               ? (pad_x + curve_w * bend)
                               : (pad_x + curve_w * (1.0 - bend));
                double y = top + t * H;
                if (i > 0)
                {
                    b.lines.push_back({(int)std::lround(prev_x), (int)std::lround(prev_y),
                                       (int)std::lround(x), (int)std::lround(y), thick, col});
                }
                prev_x = x;
                prev_y = y;
            }
            return b;
        }

        if (d == "[" || d == "]")
        {
            int hook = s(7);
            int pad_x = s(3);
            b.w = hook + 2 * pad_x;
            b.asc = target_asc + pad_v;
            b.desc = target_desc + pad_v;

            int vx = (d == "[") ? pad_x : (pad_x + hook - thick);
            b.rects.push_back({vx, top, thick, H, col});
            b.rects.push_back({pad_x, top, hook, thick, col});
            b.rects.push_back({pad_x, bot - thick, hook, thick, col});
            return b;
        }

        if (d == "{" || d == "}")
        {
            int cw = s(12);
            int pad_x = s(3);
            b.w = cw + 2 * pad_x;
            b.asc = target_asc + pad_v;
            b.desc = target_desc + pad_v;

            bool is_left = (d == "{");
            int x_outer = is_left ? pad_x : (pad_x + cw);
            int x_mid   = pad_x + cw / 2;
            int x_inner = is_left ? (pad_x + cw) : pad_x;
            int mid_y = (top + bot) / 2;
            int r = std::min(s(6), H / 6);

            b.lines.push_back({x_inner, top, x_mid, top + r, thick, col});
            b.lines.push_back({x_mid, top + r, x_mid, mid_y - r, thick, col});
            b.lines.push_back({x_mid, mid_y - r, x_outer, mid_y, thick, col});
            b.lines.push_back({x_outer, mid_y, x_mid, mid_y + r, thick, col});
            b.lines.push_back({x_mid, mid_y + r, x_mid, bot - r, thick, col});
            b.lines.push_back({x_mid, bot - r, x_inner, bot, thick, col});
            return b;
        }

        if (d == "|" || d == "‖")
        {
            int pad_x = s(4);
            bool dbl = (d == "‖");
            int gap = dbl ? s(4) : 0;
            b.w = 2 * pad_x + thick + (dbl ? (gap + thick) : 0);
            b.asc = target_asc + pad_v;
            b.desc = target_desc + pad_v;
            b.rects.push_back({pad_x, top, thick, H, col});
            if (dbl)
                b.rects.push_back({pad_x + thick + gap, top, thick, H, col});
            return b;
        }

        if (d == "⟨" || d == "⟩")
        {
            int cw = s(10);
            int pad_x = s(3);
            b.w = cw + 2 * pad_x;
            b.asc = target_asc + pad_v;
            b.desc = target_desc + pad_v;
            int mid_y = (top + bot) / 2;
            int x_tip = (d == "⟨") ? pad_x : (pad_x + cw);
            int x_end = (d == "⟨") ? (pad_x + cw) : pad_x;
            b.lines.push_back({x_end, top, x_tip, mid_y, thick, col});
            b.lines.push_back({x_tip, mid_y, x_end, bot, thick, col});
            return b;
        }

        return make_text_box(d, 0, false, false, color);
    }

    static bool is_open_delim(const std::string &d)
    {
        return d == "(" || d == "[" || d == "{" || d == "⟨";
    }

    static bool is_close_delim(const std::string &d)
    {
        return d == ")" || d == "]" || d == "}" || d == "⟩";
    }

    static std::string matching_close_delim(const std::string &open)
    {
        if (open == "(") return ")";
        if (open == "[") return "]";
        if (open == "{") return "}";
        if (open == "⟨") return "⟩";
        return "";
    }

    static bool is_neutral_delim(const std::string &d)
    {
        return d == "|" || d == "‖";
    }

    static bool is_relation_op(const std::string &op)
    {
        return op == "=" || op == "≈" || op == "≡" || op == "≠" ||
               op == "<" || op == ">" || op == "≤" || op == "≥" ||
               op == "⇒" || op == "⇔" || op == "→";
    }

    static std::string extract_mo_text(xmlNode *n)
    {
        if (!n || n->type != XML_ELEMENT_NODE) return "";
        if (to_lower_ascii((const char *)n->name) != "mo") return "";
        xmlChar *t = xmlNodeGetContent(n);
        std::string s_raw = t ? trim_whitespace(normalize_math_alphanum_styled((const char *)t)) : "";
        if (t) xmlFree(t);
        return s_raw;
    }

    static std::string extract_script_base_close_delim(xmlNode *n, int &out_color, int default_color)
    {
        if (!n || n->type != XML_ELEMENT_NODE) return "";
        std::string tag = to_lower_ascii((const char *)n->name);
        if (tag != "msub" && tag != "msup" && tag != "msubsup") return "";
        std::vector<xmlNode *> sc = elem_children(n);
        if (sc.size() < 2) return "";
        if (get_xml_attr(sc[0], "stretchy") == "false") return "";
        std::string txt = extract_mo_text(sc[0]);
        if (!is_close_delim(txt)) return "";
        out_color = default_color;
        std::string mc = get_xml_attr(sc[0], "mathcolor");
        if (!mc.empty()) parse_hex_color(mc, out_color);
        return txt;
    }

    MathBox attach_scripts(const MathBox &base, xmlNode *node, int lvl, int col, int depth) const
    {
        std::string tag = to_lower_ascii((const char *)node->name);
        std::vector<xmlNode *> ch = elem_children(node);
        int slvl = std::min(2, lvl + 1);
        MathBox sub, sup;
        bool has_sub = (tag == "msub" || tag == "msubsup");
        bool has_sup = (tag == "msup" || (tag == "msubsup" && ch.size() >= 3));

        if (has_sub && ch.size() >= 2) sub = layout_node(ch[1], slvl, col, depth + 1);
        if (tag == "msup" && ch.size() >= 2) sup = layout_node(ch[1], slvl, col, depth + 1);
        else if (tag == "msubsup" && ch.size() >= 3) sup = layout_node(ch[2], slvl, col, depth + 1);

        MathBox b;
        b.blit(base, 0, 0);
        b.asc = base.asc;
        b.desc = base.desc;

        int script_x = base.w + s(1);
        int script_w = 0;

        if (has_sub && sub.w > 0)
        {
            int sub_y = base.desc - sub.asc / 3 + s(2);
            b.blit(sub, script_x, sub_y);
            b.desc = std::max(b.desc, sub_y + sub.desc);
            b.asc = std::max(b.asc, -(sub_y - sub.asc));
            script_w = std::max(script_w, sub.w);
        }
        if (has_sup && sup.w > 0)
        {
            int sup_y = -(base.asc - sup.desc / 3 + s(2));
            b.blit(sup, script_x, sup_y);
            b.asc = std::max(b.asc, -(sup_y - sup.asc));
            b.desc = std::max(b.desc, sup_y + sup.desc);
            script_w = std::max(script_w, sup.w);
        }

        b.w = script_x + script_w + s(1);
        return b;
    }

    MathBox layout_mrow_children(const std::vector<xmlNode *> &ch, int lvl, int color, int depth) const
    {
        MathBox out;
        if (ch.empty()) return out;

        struct Item
        {
            bool is_delim;
            bool is_script_close;
            bool resolved;
            std::string delim_text;
            std::string op_text;
            int item_color;
            xmlNode *node;
            MathBox box;
            Item() : is_delim(false), is_script_close(false), resolved(false), item_color(BLACK), node(NULL) {}
        };

        std::vector<Item> items(ch.size());

        for (size_t i = 0; i < ch.size(); i++)
        {
            xmlNode *n = ch[i];
            items[i].node = n;
            std::string tag = to_lower_ascii((const char *)n->name);
            int ic = color;
            std::string mc = get_xml_attr(n, "mathcolor");
            if (!mc.empty()) parse_hex_color(mc, ic);
            items[i].item_color = ic;

            if (tag == "mo")
            {
                std::string s_raw = extract_mo_text(n);
                items[i].op_text = s_raw;
                if (is_stretchy_delim(s_raw) && get_xml_attr(n, "stretchy") != "false")
                {
                    items[i].is_delim = true;
                    items[i].delim_text = s_raw;
                    continue;
                }
            }

            // Detect closing delimiter wrapped in <msub>/<msup>/<msubsup> like (A·B)_{ij} or (M)^T
            int close_col = ic;
            std::string sc_close = extract_script_base_close_delim(n, close_col, ic);
            if (!sc_close.empty())
            {
                items[i].is_script_close = true;
                items[i].delim_text = sc_close;
                items[i].item_color = close_col;
            }

            items[i].box = layout_node(n, lvl, color, depth + 1);
        }

        int norm_h = mf.font_h[clamp_lvl(lvl)];
        int tall_thresh = (norm_h * 13) / 10;

        auto make_delim_box = [&](const std::string &d, int asc, int desc, int col_d) -> MathBox {
            if (asc + desc > tall_thresh)
                return make_stretchy_delim(d, asc, desc, col_d);
            return make_text_box(d, lvl, false, false, col_d, false, s(1), s(1));
        };

        // Pass 1: Match open/close delimiter pairs and stretch ONLY to enclosed items
        for (size_t i = 0; i < items.size(); i++)
        {
            if (!items[i].is_delim || items[i].resolved || !is_open_delim(items[i].delim_text))
                continue;

            std::string want_close = matching_close_delim(items[i].delim_text);
            int nest = 0;
            size_t match_j = items.size();
            for (size_t j = i + 1; j < items.size(); j++)
            {
                if (items[j].is_delim && items[j].delim_text == items[i].delim_text)
                    nest++;
                else if ((items[j].is_delim || items[j].is_script_close) && items[j].delim_text == want_close)
                {
                    if (nest == 0)
                    {
                        match_j = j;
                        break;
                    }
                    nest--;
                }
            }

            int enc_asc = 0, enc_desc = 0;
            if (match_j < items.size())
            {
                for (size_t k = i + 1; k < match_j; k++)
                {
                    if (items[k].is_delim) continue;
                    if (items[k].box.asc > enc_asc) enc_asc = items[k].box.asc;
                    if (items[k].box.desc > enc_desc) enc_desc = items[k].box.desc;
                }
                items[i].box = make_delim_box(items[i].delim_text, enc_asc, enc_desc, items[i].item_color);
                items[i].resolved = true;

                if (items[match_j].is_delim)
                {
                    items[match_j].box = make_delim_box(items[match_j].delim_text, enc_asc, enc_desc, items[match_j].item_color);
                    items[match_j].resolved = true;
                }
                else if (items[match_j].is_script_close && enc_asc + enc_desc > tall_thresh)
                {
                    MathBox stretched = make_stretchy_delim(items[match_j].delim_text, enc_asc, enc_desc, items[match_j].item_color);
                    int node_col = color;
                    std::string mc = get_xml_attr(items[match_j].node, "mathcolor");
                    if (!mc.empty()) parse_hex_color(mc, node_col);
                    items[match_j].box = attach_scripts(stretched, items[match_j].node, lvl, node_col, depth + 1);
                    items[match_j].resolved = true;
                }
            }
            else
            {
                // Unmatched opening delimiter (e.g. piecewise left brace before <mtable>):
                // stretch only to immediately following non-delimiter sibling
                if (i + 1 < items.size() && !items[i + 1].is_delim)
                {
                    enc_asc = items[i + 1].box.asc;
                    enc_desc = items[i + 1].box.desc;
                }
                items[i].box = make_delim_box(items[i].delim_text, enc_asc, enc_desc, items[i].item_color);
                items[i].resolved = true;
            }
        }

        // Pass 2: Match neutral delimiters (| ... |, ‖ ... ‖) within the same expression side
        for (size_t i = 0; i < items.size(); i++)
        {
            if (!items[i].is_delim || items[i].resolved || !is_neutral_delim(items[i].delim_text))
                continue;
            size_t match_j = items.size();
            for (size_t j = i + 1; j < items.size(); j++)
            {
                if (is_relation_op(items[j].op_text)) break;
                if (items[j].is_delim && !items[j].resolved && items[j].delim_text == items[i].delim_text)
                {
                    match_j = j;
                    break;
                }
            }
            int enc_asc = 0, enc_desc = 0;
            if (match_j < items.size())
            {
                for (size_t k = i + 1; k < match_j; k++)
                {
                    if (items[k].is_delim) continue;
                    if (items[k].box.asc > enc_asc) enc_asc = items[k].box.asc;
                    if (items[k].box.desc > enc_desc) enc_desc = items[k].box.desc;
                }
                items[i].box = make_delim_box(items[i].delim_text, enc_asc, enc_desc, items[i].item_color);
                items[i].resolved = true;
                items[match_j].box = make_delim_box(items[match_j].delim_text, enc_asc, enc_desc, items[match_j].item_color);
                items[match_j].resolved = true;
            }
            else
            {
                // Single vertical bar (e.g. evaluation bar or set-builder): check immediate neighbors
                if (i > 0 && !items[i - 1].is_delim)
                {
                    enc_asc = std::max(enc_asc, items[i - 1].box.asc);
                    enc_desc = std::max(enc_desc, items[i - 1].box.desc);
                }
                if (i + 1 < items.size() && !items[i + 1].is_delim)
                {
                    enc_asc = std::max(enc_asc, items[i + 1].box.asc);
                    enc_desc = std::max(enc_desc, items[i + 1].box.desc);
                }
                items[i].box = make_delim_box(items[i].delim_text, enc_asc, enc_desc, items[i].item_color);
                items[i].resolved = true;
            }
        }

        // Pass 3: Any remaining unmatched closing delimiter stretches only to its immediate predecessor
        for (size_t i = 0; i < items.size(); i++)
        {
            if (!items[i].is_delim || items[i].resolved) continue;
            int enc_asc = 0, enc_desc = 0;
            if (i > 0 && !items[i - 1].is_delim)
            {
                enc_asc = items[i - 1].box.asc;
                enc_desc = items[i - 1].box.desc;
            }
            items[i].box = make_delim_box(items[i].delim_text, enc_asc, enc_desc, items[i].item_color);
            items[i].resolved = true;
        }

        int cur_x = 0;
        for (size_t i = 0; i < items.size(); i++)
        {
            if (items[i].box.w == 0 && items[i].box.h() == 0) continue;
            out.blit(items[i].box, cur_x, 0);
            cur_x += items[i].box.w;
            if (items[i].box.asc > out.asc) out.asc = items[i].box.asc;
            if (items[i].box.desc > out.desc) out.desc = items[i].box.desc;
        }
        out.w = cur_x;
        return out;
    }

    MathBox layout_node(xmlNode *node, int lvl, int color, int depth) const
    {
        MathBox empty;
        if (!node || depth > 48) return empty;

        if (node->type == XML_TEXT_NODE)
        {
            if (!node->content) return empty;
            bool bld = false, ita = false;
            std::string t = trim_whitespace(normalize_math_alphanum_styled((const char *)node->content, &bld, &ita));
            if (t.empty()) return empty;
            return make_text_box(t, lvl, bld, ita, color);
        }
        if (node->type != XML_ELEMENT_NODE) return empty;

        std::string tag = to_lower_ascii((const char *)node->name);
        if (tag == "mphantom" || tag == "annotation" || tag == "annotation-xml" || tag == "merror")
            return empty;

        // Inherit <mstyle mathcolor="..."> or element mathcolor attribute
        int col = color;
        std::string mc = get_xml_attr(node, "mathcolor");
        if (!mc.empty()) parse_hex_color(mc, col);

        if (tag == "mspace")
        {
            MathBox sp;
            sp.w = s(8);
            sp.asc = mf.font_h[clamp_lvl(lvl)] / 2;
            sp.desc = sp.asc;
            return sp;
        }

        if (tag == "mi" || tag == "mn" || tag == "mtext")
        {
            xmlChar *raw = xmlNodeGetContent(node);
            if (!raw) return empty;
            bool bld = false, ita = false;
            std::string txt = trim_whitespace(normalize_math_alphanum_styled((const char *)raw, &bld, &ita));
            xmlFree(raw);
            if (txt.empty()) return empty;

            std::string mv = get_xml_attr(node, "mathvariant");
            if (mv == "bold" || mv == "bold-italic") bld = true;
            if (mv == "italic" || mv == "bold-italic") ita = true;
            if (mv == "normal") { bld = false; ita = false; }

            // Standard MathML rule: single-character <mi> (Latin or lowercase Greek) defaults to italic
            if (tag == "mi" && mv != "normal" && !ita &&
                ((txt.size() == 1 && ((txt[0] >= 'a' && txt[0] <= 'z') || (txt[0] >= 'A' && txt[0] <= 'Z'))) ||
                 is_single_lowercase_greek(txt)))
            {
                ita = true;
            }
            if (tag == "mtext")
                return make_text_box(txt, lvl, bld, false, col, false, s(3), s(3));

            return make_text_box(txt, lvl, bld, ita, col, false, s(1), s(1));
        }

        if (tag == "mo")
        {
            xmlChar *raw = xmlNodeGetContent(node);
            if (!raw) return empty;
            std::string txt = trim_whitespace(normalize_math_alphanum_styled((const char *)raw));
            xmlFree(raw);
            if (txt.empty()) return empty;

            bool big = (lvl == 0 && is_big_operator(txt));
            int pad_l = 0, pad_r = 0;
            if (is_binary_spaced_op(txt))
            {
                pad_l = (lvl == 0) ? s(6) : s(3);
                pad_r = (lvl == 0) ? s(6) : s(3);
            }
            else if (txt == "," || txt == ";")
            {
                pad_r = s(5);
            }
            else if (big)
            {
                pad_l = s(2);
                pad_r = s(4);
            }
            return make_text_box(txt, lvl, false, false, col, big, pad_l, pad_r);
        }

        std::vector<xmlNode *> ch = elem_children(node);

        // ---- Stacked 2D Fraction: <mfrac>(num, den) ----
        if (tag == "mfrac" && ch.size() >= 2)
        {
            int child_lvl = std::min(2, lvl + 1);
            MathBox num = layout_node(ch[0], child_lvl, col, depth + 1);
            MathBox den = layout_node(ch[1], child_lvl, col, depth + 1);

            int pad_x = s(5);
            int gap_y = s(4);
            int bar_h = std::max(2, s(2));
            int content_w = std::max(num.w, den.w);

            MathBox b;
            b.w = content_w + 2 * pad_x;
            b.asc = bar_h / 2 + gap_y + num.h();
            b.desc = bar_h - bar_h / 2 + gap_y + den.h();

            int num_x = pad_x + (content_w - num.w) / 2;
            int num_y = -(bar_h / 2 + gap_y + num.desc);
            b.blit(num, num_x, num_y);

            // Crisp horizontal fraction bar centered on math axis (y = 0)
            b.rects.push_back({s(2), -bar_h / 2, b.w - s(4), bar_h, color_mode ? col : BLACK});

            int den_x = pad_x + (content_w - den.w) / 2;
            int den_y = (bar_h - bar_h / 2) + gap_y + den.asc;
            b.blit(den, den_x, den_y);
            return b;
        }

        // ---- 2D Subscript / Superscript: <msub>, <msup>, <msubsup> ----
        if ((tag == "msub" || tag == "msup" || tag == "msubsup") && ch.size() >= 2)
        {
            MathBox base = layout_node(ch[0], lvl, col, depth + 1);
            return attach_scripts(base, node, lvl, col, depth);
        }

        // ---- Stacked Limits / Accents: <munder>, <mover>, <munderover> ----
        if ((tag == "munder" || tag == "mover" || tag == "munderover") && ch.size() >= 2)
        {
            MathBox base = layout_node(ch[0], lvl, col, depth + 1);
            int slvl = std::min(2, lvl + 1);
            MathBox under, over;
            bool has_u = (tag == "munder" || tag == "munderover");
            bool has_o = (tag == "mover" || (tag == "munderover" && ch.size() >= 3));

            if (has_u) under = layout_node(ch[1], slvl, col, depth + 1);
            if (tag == "mover") over = layout_node(ch[1], slvl, col, depth + 1);
            else if (tag == "munderover" && ch.size() >= 3) over = layout_node(ch[2], slvl, col, depth + 1);

            int max_w = base.w;
            if (has_u) max_w = std::max(max_w, under.w);
            if (has_o) max_w = std::max(max_w, over.w);

            int gap = s(2);
            MathBox b;
            b.w = max_w + s(4);
            b.asc = base.asc;
            b.desc = base.desc;

            b.blit(base, s(2) + (max_w - base.w) / 2, 0);

            if (has_o && over.w > 0)
            {
                int oy = -(base.asc + gap + over.desc);
                b.blit(over, s(2) + (max_w - over.w) / 2, oy);
                b.asc = base.asc + gap + over.h();
            }
            if (has_u && under.w > 0)
            {
                int uy = base.desc + gap + under.asc;
                b.blit(under, s(2) + (max_w - under.w) / 2, uy);
                b.desc = base.desc + gap + under.h();
            }
            return b;
        }

        // ---- 2D Radical with Top Vinculum Bar: <msqrt>, <mroot> ----
        if (tag == "msqrt" || (tag == "mroot" && ch.size() >= 2))
        {
            MathBox inner;
            MathBox idx_box;
            if (tag == "msqrt")
                inner = layout_mrow_children(ch, lvl, col, depth + 1);
            else
            {
                inner = layout_node(ch[0], lvl, col, depth + 1);
                idx_box = layout_node(ch[1], std::min(2, lvl + 2), col, depth + 1);
            }

            int bar_h = std::max(2, s(2));
            int top_pad = s(7);
            int rad_w = s(16);
            int left_extra = idx_box.w > 0 ? std::max(0, idx_box.w - rad_w / 2 + s(2)) : 0;
            int total_left = left_extra + rad_w;
            int col_draw = color_mode ? col : BLACK;

            MathBox b;
            b.w = total_left + inner.w + s(5);
            b.asc = inner.asc + top_pad + bar_h;
            b.desc = std::max(inner.desc, s(4));

            int y_top = -b.asc + bar_h / 2;
            int y_bot = b.desc - s(2);
            int y_mid = (y_top + y_bot) / 2;

            // Crisp vector radical check-mark + horizontal top bar
            b.lines.push_back({left_extra + s(2), y_mid + s(2), left_extra + s(6), y_mid, bar_h, col_draw});
            b.lines.push_back({left_extra + s(6), y_mid, left_extra + s(10), y_bot, bar_h, col_draw});
            b.lines.push_back({left_extra + s(10), y_bot, total_left, y_top, bar_h, col_draw});
            b.rects.push_back({total_left, -b.asc, inner.w + s(4), bar_h, col_draw});

            if (idx_box.w > 0)
                b.blit(idx_box, s(1), y_mid - idx_box.desc - s(2));

            b.blit(inner, total_left + s(2), 0);
            return b;
        }

        // ---- 2D Aligned Matrix / Equation System Grid: <mtable> ----
        if (tag == "mtable")
        {
            struct CellInfo
            {
                MathBox box;
                int align; // -1=left, 0=center, 1=right
            };
            std::vector<std::vector<CellInfo> > grid;
            int max_cols = 0;

            for (size_t r = 0; r < ch.size(); r++)
            {
                std::string rtag = to_lower_ascii((const char *)ch[r]->name);
                if (rtag != "mtr" && rtag != "mlabeledtr") continue;
                std::vector<xmlNode *> tds = elem_children(ch[r]);
                std::vector<CellInfo> row;
                for (size_t c = 0; c < tds.size(); c++)
                {
                    CellInfo ci;
                    ci.align = 0;
                    std::string cls = get_xml_attr(tds[c], "class");
                    std::string ca = get_xml_attr(tds[c], "columnalign");
                    if (cls.find("columnalign-r") != std::string::npos || ca == "right") ci.align = 1;
                    else if (cls.find("columnalign-l") != std::string::npos || ca == "left") ci.align = -1;
                    ci.box = layout_node(tds[c], lvl, col, depth + 1);
                    row.push_back(ci);
                }
                if ((int)row.size() > max_cols) max_cols = (int)row.size();
                if (!row.empty()) grid.push_back(row);
            }

            if (grid.empty() || max_cols == 0) return empty;

            std::vector<int> col_w((size_t)max_cols, 0);
            std::vector<int> row_asc(grid.size(), 0);
            std::vector<int> row_desc(grid.size(), 0);

            for (size_t r = 0; r < grid.size(); r++)
            {
                for (size_t c = 0; c < grid[r].size(); c++)
                {
                    if (grid[r][c].box.w > col_w[c]) col_w[c] = grid[r][c].box.w;
                    if (grid[r][c].box.asc > row_asc[r]) row_asc[r] = grid[r][c].box.asc;
                    if (grid[r][c].box.desc > row_desc[r]) row_desc[r] = grid[r][c].box.desc;
                }
            }

            int col_gap = s(18);
            int row_gap = s(8);
            int total_w = 0;
            for (int c = 0; c < max_cols; c++)
            {
                if (c > 0) total_w += col_gap;
                total_w += col_w[(size_t)c];
            }
            int total_h = 0;
            for (size_t r = 0; r < grid.size(); r++)
            {
                if (r > 0) total_h += row_gap;
                total_h += row_asc[r] + row_desc[r];
            }

            // Center the entire table vertically on the math axis (y = 0)
            MathBox b;
            b.w = total_w;
            b.asc = total_h / 2;
            b.desc = total_h - b.asc;

            int cur_y = -b.asc;
            for (size_t r = 0; r < grid.size(); r++)
            {
                int row_base_y = cur_y + row_asc[r];
                int cur_x = 0;
                for (size_t c = 0; c < grid[r].size(); c++)
                {
                    const CellInfo &ci = grid[r][c];
                    int dx = cur_x;
                    if (ci.align == 0) dx = cur_x + (col_w[c] - ci.box.w) / 2;
                    else if (ci.align > 0) dx = cur_x + (col_w[c] - ci.box.w);
                    b.blit(ci.box, dx, row_base_y);
                    cur_x += col_w[c] + col_gap;
                }
                cur_y += row_asc[r] + row_desc[r] + row_gap;
            }
            return b;
        }

        // ---- <mfenced> ----
        if (tag == "mfenced")
        {
            MathBox inner = layout_mrow_children(ch, lvl, col, depth + 1);
            std::string op = get_xml_attr(node, "open");
            std::string cl = get_xml_attr(node, "close");
            if (op.empty()) op = "(";
            if (cl.empty()) cl = ")";
            MathBox lb = make_stretchy_delim(op, inner.asc, inner.desc, col);
            MathBox rb = make_stretchy_delim(cl, inner.asc, inner.desc, col);
            MathBox b;
            b.blit(lb, 0, 0);
            b.blit(inner, lb.w, 0);
            b.blit(rb, lb.w + inner.w, 0);
            b.w = lb.w + inner.w + rb.w;
            b.asc = std::max(inner.asc, std::max(lb.asc, rb.asc));
            b.desc = std::max(inner.desc, std::max(lb.desc, rb.desc));
            return b;
        }

        // Default container: <math>, <mrow>, <mstyle>, <mtd>, <semantics>, <mpadded>
        if (!ch.empty())
            return layout_mrow_children(ch, lvl, col, depth + 1);

        // Fallback text inside container with no element children
        xmlChar *txt = xmlNodeGetContent(node);
        if (!txt) return empty;
        bool bld = false, ita = false;
        std::string ts = trim_whitespace(normalize_math_alphanum_styled((const char *)txt, &bld, &ita));
        xmlFree(txt);
        return ts.empty() ? empty : make_text_box(ts, lvl, bld, ita, col);
    }

    // Find the main horizontal sequence of nodes inside <math><mrow><mstyle>...</mstyle></mrow></math>
    // so we can wrap cleanly at top-level '=' operators when an equation is wider than max_width!
    std::vector<xmlNode *> unwrap_top_sequence(xmlNode *math_root) const
    {
        xmlNode *cur = math_root;
        for (int hops = 0; hops < 6 && cur; hops++)
        {
            std::vector<xmlNode *> ch = elem_children(cur);
            if (ch.size() == 1)
            {
                std::string t = to_lower_ascii((const char *)ch[0]->name);
                if (t == "mrow" || t == "mstyle" || t == "semantics" || t == "mpadded")
                {
                    cur = ch[0];
                    continue;
                }
            }
            return ch;
        }
        return elem_children(cur);
    }
};
} // namespace

MathFontSet::MathFontSet() : big_sym(NULL), big_h(36)
{
    for (int i = 0; i < 3; i++)
    {
        serif_reg[i] = NULL;
        serif_ita[i] = NULL;
        serif_bld[i] = NULL;
        serif_bi[i] = NULL;
        sym[i] = NULL;
        font_h[i] = 24;
    }
}

void open_math_fonts(MathFontSet &mf, int body_px)
{
    close_math_fonts(mf);
    if (body_px < 14) body_px = 14;
    int sizes[3] = {
        body_px,
        std::max(12, (body_px * 74) / 100),
        std::max(11, (body_px * 58) / 100)
    };
    for (int i = 0; i < 3; i++)
    {
        mf.serif_reg[i] = open_f3("LiberationSerif", "LiberationSerif-Regular", "LiberationSans", sizes[i]);
        mf.serif_ita[i] = open_f3("LiberationSerif-Italic", "LiberationSans-Italic", "LiberationSerif", sizes[i]);
        mf.serif_bld[i] = open_f3("LiberationSerif-Bold", "LiberationSans-Bold", "LiberationSerif", sizes[i]);
        mf.serif_bi[i]  = open_f3("LiberationSerif-BoldItalic", "LiberationSerif-Bold", "LiberationSans-Bold", sizes[i]);
        mf.sym[i]       = open_f3("DejaVuSans", "DejaVuSansMono", "LiberationSans", sizes[i]);
        mf.font_h[i]    = (int)(sizes[i] * 1.24);
    }
    int big_px = (body_px * 145) / 100;
    mf.big_sym = open_f3("DejaVuSans", "DejaVuSansMono", "LiberationSans", big_px);
    mf.big_h = (int)(big_px * 1.22);
}

void close_math_fonts(MathFontSet &mf)
{
    for (int i = 0; i < 3; i++)
    {
        if (mf.serif_reg[i]) CloseFont(mf.serif_reg[i]);
        if (mf.serif_ita[i]) CloseFont(mf.serif_ita[i]);
        if (mf.serif_bld[i]) CloseFont(mf.serif_bld[i]);
        if (mf.serif_bi[i])  CloseFont(mf.serif_bi[i]);
        if (mf.sym[i])       CloseFont(mf.sym[i]);
    }
    if (mf.big_sym) CloseFont(mf.big_sym);
    mf = MathFontSet();
}

std::string normalize_math_alphanum_styled(const std::string &s, bool *out_bold, bool *out_italic)
{
    if (out_bold) *out_bold = false;
    if (out_italic) *out_italic = false;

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

        // Invisible MathML operators (U+2061..U+2064)
        if (cp >= 0x2061 && cp <= 0x2064)
        {
            i += len;
            continue;
        }

        // Plane-1 Mathematical Alphanumeric Symbols (U+1D400..U+1D7FF)
        if (cp >= 0x1D400 && cp <= 0x1D7FF)
        {
            unsigned int mapped = 0;
            if (cp <= 0x1D6A3)
            {
                unsigned int blk = (cp - 0x1D400) / 52;
                unsigned int off = (cp - 0x1D400) % 52;
                // Block styles: 0=Bold, 1=Italic, 2=BoldItalic, 3=Script, 4=BoldScript,
                // 5=Fraktur, 6=DoubleStruck, 7=BoldFraktur, 8=Sans, 9=SansBold, 10=SansItalic, 11=SansBI, 12=Mono
                if (out_bold && (blk == 0 || blk == 2 || blk == 4 || blk == 7 || blk == 9 || blk == 11))
                    *out_bold = true;
                if (out_italic && (blk == 1 || blk == 2 || blk == 3 || blk == 4 || blk == 10 || blk == 11))
                    *out_italic = true;
                // Preserve common blackboard letters ℝ ℕ ℤ ℚ ℂ
                if (blk == 6 && off == ('R' - 'A')) mapped = 0x211D;
                else if (blk == 6 && off == ('N' - 'A')) mapped = 0x2115;
                else if (blk == 6 && off == ('Z' - 'A')) mapped = 0x2124;
                else if (blk == 6 && off == ('Q' - 'A')) mapped = 0x211A;
                else if (blk == 6 && off == ('C' - 'A')) mapped = 0x2102;
                else mapped = (off < 26) ? ('A' + off) : ('a' + (off - 26));
            }
            else if (cp == 0x1D6A4) { mapped = 'i'; if (out_italic) *out_italic = true; }
            else if (cp == 0x1D6A5) { mapped = 'j'; if (out_italic) *out_italic = true; }
            else if (cp >= 0x1D6A8 && cp <= 0x1D7C9)
            {
                unsigned int blk = (cp - 0x1D6A8) / 58;
                unsigned int off = (cp - 0x1D6A8) % 58;
                if (out_bold && (blk == 0 || blk == 2 || blk == 3 || blk == 4)) *out_bold = true;
                if (out_italic && (blk == 1 || blk == 2 || blk == 4)) *out_italic = true;
                if (off < 25) mapped = 0x0391 + off;
                else if (off == 25) mapped = 0x2207;
                else if (off >= 26 && off <= 50) mapped = 0x03B1 + (off - 26);
                else if (off == 51) mapped = 0x2202;
                else if (off == 52) mapped = 0x03B5;
                else if (off == 53) mapped = 0x03B8;
                else if (off == 54) mapped = 0x03BA;
                else if (off == 55) mapped = 0x03C6;
                else if (off == 56) mapped = 0x03C1;
                else if (off == 57) mapped = 0x03C0;
            }
            else if (cp >= 0x1D7CE && cp <= 0x1D7FF)
            {
                unsigned int blk = (cp - 0x1D7CE) / 10;
                if (out_bold && (blk == 0 || blk == 3)) *out_bold = true;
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

bool layout_mathml_2d(const std::string &mathml_xml, const MathFontSet &mf,
                      int max_width, bool color_mode, float ui_scale,
                      MathRenderResult &out)
{
    out = MathRenderResult();
    if (mathml_xml.empty() || max_width < 80) return false;

    std::string wrapped = "<html><head><meta charset=\"UTF-8\"></head><body>" + mathml_xml + "</body></html>";
    htmlDocPtr doc = htmlReadMemory(wrapped.c_str(), (int)wrapped.size(), "", "UTF-8",
                                    HTML_PARSE_RECOVER | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
    if (!doc) return false;

    // Locate the <math> element
    xmlNode *math_el = NULL;
    std::vector<xmlNode *> stack;
    stack.push_back(xmlDocGetRootElement(doc));
    while (!stack.empty() && !math_el)
    {
        xmlNode *n = stack.back();
        stack.pop_back();
        for (xmlNode *c = n; c != NULL; c = c->next)
        {
            if (c->type == XML_ELEMENT_NODE)
            {
                if (to_lower_ascii((const char *)c->name) == "math")
                {
                    math_el = c;
                    break;
                }
                if (c->children) stack.push_back(c->children);
            }
        }
    }

    if (!math_el)
    {
        xmlFreeDoc(doc);
        return false;
    }

    MathBuilder mb(mf, color_mode, ui_scale);
    MathBox box = mb.layout_node(math_el, 0, BLACK, 0);

    // If wider than max_width at level 0, first try laying out at compact level 1 (~74% size)
    if (box.w > max_width)
    {
        MathBox compact = mb.layout_node(math_el, 1, BLACK, 0);
        if (compact.w <= max_width)
        {
            box = compact;
        }
        else
        {
            // Still wider than max_width: break cleanly at top-level '=' or ',' operators into stacked lines!
            std::vector<xmlNode *> seq = mb.unwrap_top_sequence(math_el);
            if (seq.size() > 2)
            {
                std::vector<MathBox> lines;
                std::vector<xmlNode *> cur_chunk;
                auto flush_chunk = [&]() {
                    if (cur_chunk.empty()) return;
                    MathBox lb = mb.layout_mrow_children(cur_chunk, 1, BLACK, 0);
                    if (lb.w > 0 || lb.h() > 0) lines.push_back(lb);
                    cur_chunk.clear();
                };

                int cur_est_w = 0;
                for (size_t i = 0; i < seq.size(); i++)
                {
                    xmlNode *sn = seq[i];
                    std::string tag = to_lower_ascii((const char *)sn->name);
                    bool is_break_op = false;
                    if (tag == "mo")
                    {
                        xmlChar *t = xmlNodeGetContent(sn);
                        std::string op = t ? trim_whitespace((const char *)t) : "";
                        if (t) xmlFree(t);
                        if (op == "=" || op == "≈" || op == "≡" || op == "⇒" || op == "⇔")
                            is_break_op = true;
                    }
                    MathBox probe = mb.layout_node(sn, 1, BLACK, 0);
                    if (is_break_op && !cur_chunk.empty() && cur_est_w + probe.w > (max_width * 7) / 10)
                    {
                        flush_chunk();
                        cur_est_w = 0;
                    }
                    else if (!cur_chunk.empty() && cur_est_w + probe.w > max_width)
                    {
                        flush_chunk();
                        cur_est_w = 0;
                    }
                    cur_chunk.push_back(sn);
                    cur_est_w += probe.w;
                }
                flush_chunk();

                if (lines.size() > 1)
                {
                    MathBox stacked;
                    int line_gap = mb.s(12);
                    int cy = 0;
                    for (size_t li = 0; li < lines.size(); li++)
                    {
                        int indent = (li > 0) ? mb.s(24) : 0;
                        stacked.blit(lines[li], indent, cy + lines[li].asc);
                        if (indent + lines[li].w > stacked.w)
                            stacked.w = indent + lines[li].w;
                        cy += lines[li].h() + line_gap;
                    }
                    if (cy > line_gap) cy -= line_gap;
                    stacked.asc = cy / 2;
                    stacked.desc = cy - stacked.asc;
                    // Shift all children up by stacked.asc so coordinates remain axis-relative
                    for (size_t i = 0; i < stacked.texts.size(); i++) stacked.texts[i].y -= stacked.asc;
                    for (size_t i = 0; i < stacked.rects.size(); i++) stacked.rects[i].y -= stacked.asc;
                    for (size_t i = 0; i < stacked.lines.size(); i++) {
                        stacked.lines[i].y1 -= stacked.asc;
                        stacked.lines[i].y2 -= stacked.asc;
                    }
                    box = stacked;
                }
                else
                {
                    box = compact;
                }
            }
            else
            {
                box = compact;
            }
        }
    }

    xmlFreeDoc(doc);

    if (box.w <= 0 || box.h() <= 0)
        return false;

    // Shift origin from math-axis (y=0) to top-left (y=0)
    int y_off = box.asc;
    out.width = box.w;
    out.height = box.h();
    out.axis_y = box.asc;
    out.texts = box.texts;
    out.rects = box.rects;
    out.lines = box.lines;
    for (size_t i = 0; i < out.texts.size(); i++) out.texts[i].y += y_off;
    for (size_t i = 0; i < out.rects.size(); i++) out.rects[i].y += y_off;
    for (size_t i = 0; i < out.lines.size(); i++)
    {
        out.lines[i].y1 += y_off;
        out.lines[i].y2 += y_off;
    }
    return true;
}
