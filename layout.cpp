#include "layout.h"
#include "i18n.h"
#include "image_loader.h"
#include "utils.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
ifont *open_font_fallback(const char *p1, const char *p2, const char *p3, int size)
{
    ifont *f = OpenFont(p1, size, 1);
    if (!f && p2) f = OpenFont(p2, size, 1);
    if (!f && p3) f = OpenFont(p3, size, 1);
    return f;
}

FontRole style_to_role(int style)
{
    if (style & STYLE_CITATION) return FROLE_CITE;
    if (style & STYLE_MATH) return FROLE_MATH;
    if (style & STYLE_MONO) return FROLE_MONO;
    bool b = (style & STYLE_BOLD) != 0;
    bool it = (style & STYLE_ITALIC) != 0;
    if (b && it) return FROLE_BOLD_ITALIC;
    if (b) return FROLE_BOLD;
    if (it) return FROLE_ITALIC;
    return FROLE_BODY;
}

struct InlineToken
{
    std::string text;
    FontRole font;
    int color;
    bool is_link;
    bool is_cite;
    std::string link_title;
    std::string link_anchor;
    bool is_space;
    bool is_math;
    MathRenderResult math_box;
    int width;

    InlineToken()
        : font(FROLE_BODY), color(BLACK), is_link(false), is_cite(false),
          is_space(false), is_math(false), width(0) {}
};

int measure_text(const ReaderFonts &fonts, FontRole role, const std::string &s)
{
    if (s.empty()) return 0;
    ifont *f = fonts.get(role);
    if (!f) return (int)s.size() * 10;
    SetFont(f, BLACK);
    int w = StringWidth(s.c_str());
    return w > 0 ? w : 0;
}

void tokenize_runs(const std::vector<TextRun> &runs, const ReaderFonts &fonts,
                   FontRole forced_role, bool force_role, int base_color, int link_color,
                   std::vector<InlineToken> &out,
                   int max_math_w = 600, bool color_mode = false, float ui_scale = 1.0f)
{
    out.clear();
    for (size_t i = 0; i < runs.size(); i++)
    {
        const TextRun &r = runs[i];
        FontRole role = force_role ? forced_role : style_to_role(r.style);
        bool is_cite = ((r.style & STYLE_CITATION) != 0) && !r.link_anchor.empty();
        bool is_link = !is_cite && ((r.style & STYLE_LINK) != 0) &&
                       (!r.link_title.empty() || !r.link_anchor.empty());
        int col = is_link ? link_color : base_color;

        if (is_cite)
        {
            InlineToken ctok;
            ctok.text = r.text;
            ctok.font = FROLE_CITE;
            ctok.color = color_mode ? 0x000050DD : 0x00444444;
            ctok.is_cite = true;
            ctok.link_anchor = r.link_anchor;
            ctok.width = measure_text(fonts, FROLE_CITE, r.text) + 2;
            out.push_back(ctok);
            continue;
        }

        // Unified 2D MathML rendering for every inline <math> element!
        if (!r.mathml.empty())
        {
            InlineToken mtok;
            if (layout_mathml_2d(r.mathml, fonts.math_fonts, std::max(80, max_math_w),
                                 color_mode, ui_scale, mtok.math_box))
            {
                mtok.text = r.text;
                mtok.font = FROLE_MATH;
                mtok.color = col;
                mtok.is_link = is_link;
                mtok.link_title = r.link_title;
                mtok.link_anchor = r.link_anchor;
                mtok.is_space = false;
                mtok.is_math = true;
                mtok.width = mtok.math_box.width;
                out.push_back(mtok);
                continue;
            }
        }

        size_t pos = 0;
        while (pos < r.text.size())
        {
            if (r.text[pos] == ' ')
            {
                while (pos < r.text.size() && r.text[pos] == ' ')
                    pos++;
                InlineToken tok;
                tok.text = " ";
                tok.font = role;
                tok.color = col;
                tok.is_link = is_link;
                tok.link_title = r.link_title;
                tok.link_anchor = r.link_anchor;
                tok.is_space = true;
                tok.width = measure_text(fonts, role, " ");
                out.push_back(tok);
            }
            else
            {
                size_t start = pos;
                while (pos < r.text.size() && r.text[pos] != ' ')
                    pos++;
                InlineToken tok;
                tok.text = r.text.substr(start, pos - start);
                tok.font = role;
                tok.color = col;
                tok.is_link = is_link;
                tok.link_title = r.link_title;
                tok.link_anchor = r.link_anchor;
                tok.is_space = false;
                tok.width = measure_text(fonts, role, tok.text);
                out.push_back(tok);
            }
        }
    }
}

struct Paginator
{
    const ReaderFonts &fonts;
    int area_x;
    int area_y;
    int area_w;
    int area_h;
    bool color_mode;
    float ui_scale;
    PaginatedDoc &doc;
    int cur_y;

    Paginator(const ReaderFonts &f, int ax, int ay, int aw, int ah, bool cm, float sc, PaginatedDoc &d)
        : fonts(f), area_x(ax), area_y(ay), area_w(aw), area_h(ah), color_mode(cm), ui_scale(sc), doc(d), cur_y(ay)
    {
        doc.pages.clear();
        doc.anchor_to_page.clear();
        doc.pages.push_back(LayoutPage());
    }

    int s(int px) const
    {
        int v = (int)(px * ui_scale + 0.5f);
        return v > 0 ? v : 1;
    }

    LayoutPage &cur_page()
    {
        return doc.pages.back();
    }

    int cur_page_idx() const
    {
        return (int)doc.pages.size() - 1;
    }

    void new_page()
    {
        if (cur_y == area_y && cur_page().texts.empty() &&
            cur_page().images.empty() && cur_page().rules.empty())
            return;
        doc.pages.push_back(LayoutPage());
        cur_y = area_y;
    }

    void ensure_space(int needed_h)
    {
        if (cur_y + needed_h > area_y + area_h)
            new_page();
    }

    void add_space(int px)
    {
        if (cur_y > area_y)
            cur_y += px;
    }

    void blit_math_box(LayoutPage &pg, const MathRenderResult &mres, int ox, int oy) const
    {
        for (size_t ri = 0; ri < mres.rects.size(); ri++)
        {
            MathRectDraw r = mres.rects[ri];
            pg.rules.push_back({ox + r.x, oy + r.y, r.w, r.h, r.color});
        }
        for (size_t li = 0; li < mres.lines.size(); li++)
        {
            MathLineDraw l = mres.lines[li];
            l.x1 += ox; l.y1 += oy;
            l.x2 += ox; l.y2 += oy;
            pg.math_lines.push_back(l);
        }
        for (size_t ti = 0; ti < mres.texts.size(); ti++)
        {
            MathTextDraw t = mres.texts[ti];
            t.x += ox;
            t.y += oy;
            pg.math_texts.push_back(t);
        }
    }

    int calc_text_axis(int lh) const
    {
        int a = (fonts.math_fonts.font_h[0] * 55) / 100;
        if (lh < fonts.body_lh && fonts.body_lh > 0)
            a = (a * lh) / fonts.body_lh;
        if (a < 6) a = lh / 2;
        return a;
    }

    void emit_line(const std::vector<InlineToken> &line_toks, int left_x, int lh,
                   bool draw_quote_bar, bool draw_infobox_bg,
                   const std::string &hanging_prefix = "", FontRole prefix_font = FROLE_BODY)
    {
        int text_axis = calc_text_axis(lh);
        int line_asc = text_axis;
        int line_desc = std::max(1, lh - text_axis);

        for (size_t i = 0; i < line_toks.size(); i++)
        {
            if (line_toks[i].is_math)
            {
                int ma = line_toks[i].math_box.axis_y;
                int md = line_toks[i].math_box.height - ma;
                if (ma > line_asc) line_asc = ma;
                if (md + s(2) > line_desc) line_desc = md + s(2);
            }
        }
        int actual_lh = line_asc + line_desc;
        ensure_space(actual_lh);
        LayoutPage &pg = cur_page();
        int text_y = cur_y + line_asc - text_axis;

        if (!hanging_prefix.empty())
        {
            int pw = measure_text(fonts, prefix_font, hanging_prefix);
            PageTextSeg pseg;
            pseg.x = std::max(area_x, left_x - pw - 6);
            pseg.y = text_y;
            pseg.w = pw;
            pseg.h = lh;
            pseg.font = prefix_font;
            pseg.color = BLACK;
            pseg.underline = false;
            pseg.text = hanging_prefix;
            pg.texts.push_back(pseg);
        }

        if (draw_infobox_bg)
        {
            PageRule bg;
            bg.x = area_x;
            bg.y = cur_y - 2;
            bg.w = area_w;
            bg.h = actual_lh + 4;
            bg.color = color_mode ? 0x00EEF3F8 : 0x00F4F4F4;
            pg.rules.push_back(bg);

            PageRule lbar = {area_x, cur_y - 2, 3, actual_lh + 4, color_mode ? 0x00336699 : 0x00777777};
            pg.rules.push_back(lbar);
        }
        else if (draw_quote_bar)
        {
            PageRule bar;
            bar.x = area_x + 12;
            bar.y = cur_y;
            bar.w = 4;
            bar.h = actual_lh;
            bar.color = color_mode ? 0x00336699 : 0x00666666;
            pg.rules.push_back(bar);
        }

        // Merge adjacent non-math tokens with identical style & link target to reduce draw calls
        int x = left_x;
        size_t i = 0;
        while (i < line_toks.size())
        {
            const InlineToken &first = line_toks[i];
            if (first.is_math)
            {
                int my = cur_y + line_asc - first.math_box.axis_y;
                blit_math_box(pg, first.math_box, x, my);
                if (first.is_link)
                {
                    PageLinkHitbox hb;
                    hb.x = x - 4;
                    hb.y = my - 4;
                    hb.w = first.width + 8;
                    hb.h = first.math_box.height + 8;
                    hb.target_title = first.link_title;
                    hb.target_anchor = first.link_anchor;
                    pg.links.push_back(hb);
                }
                x += first.width;
                i++;
                continue;
            }

            if (first.is_cite)
            {
                int cw = measure_text(fonts, FROLE_CITE, first.text);
                if (cw <= 0) cw = first.width;
                int cy = text_y - s(3);

                PageTextSeg seg;
                seg.x = x + 1;
                seg.y = cy;
                seg.w = cw;
                seg.h = lh;
                seg.font = FROLE_CITE;
                seg.color = first.color;
                seg.underline = false;
                seg.text = first.text;
                pg.texts.push_back(seg);

                PageCitationHitbox chb;
                chb.x = x - s(8);
                chb.y = text_y - s(8);
                chb.w = cw + s(16);
                chb.h = lh + s(14);
                chb.cite_id = first.link_anchor;
                chb.label = first.text;
                pg.citations.push_back(chb);

                x += cw + 2;
                i++;
                continue;
            }

            std::string merged = first.text;
            int seg_w = first.width;
            size_t j = i + 1;
            while (j < line_toks.size())
            {
                const InlineToken &nxt = line_toks[j];
                if (!nxt.is_math &&
                    !nxt.is_cite &&
                    nxt.font == first.font &&
                    nxt.color == first.color &&
                    nxt.is_link == first.is_link &&
                    nxt.link_title == first.link_title &&
                    nxt.link_anchor == first.link_anchor)
                {
                    merged += nxt.text;
                    seg_w += nxt.width;
                    j++;
                }
                else
                {
                    break;
                }
            }

            // Re-measure merged string for accurate kerning/underline width
            int exact_w = measure_text(fonts, first.font, merged);
            if (exact_w <= 0) exact_w = seg_w;

            PageTextSeg seg;
            seg.x = x;
            seg.y = text_y;
            seg.w = exact_w;
            seg.h = lh;
            seg.font = first.font;
            seg.color = first.color;
            seg.underline = first.is_link;
            seg.text = merged;
            pg.texts.push_back(seg);

            if (first.is_link)
            {
                PageLinkHitbox hb;
                hb.x = x - 4;
                hb.y = text_y - 5;
                hb.w = exact_w + 8;
                hb.h = lh + 10;
                hb.target_title = first.link_title;
                hb.target_anchor = first.link_anchor;
                pg.links.push_back(hb);
            }

            x += exact_w;
            i = j;
        }

        cur_y += actual_lh;
    }

    void layout_tokens(const std::vector<InlineToken> &tokens, int left_indent, int right_indent,
                       int lh, const std::string &hanging_prefix, FontRole prefix_font,
                       bool quote_bar, bool infobox_bg)
    {
        int x0 = area_x + left_indent;
        int max_w = area_w - left_indent - right_indent;
        if (max_w < 120) max_w = 120;

        std::vector<InlineToken> line;
        int line_w = 0;
        bool first_line = true;

        auto flush_line = [&]() {
            // Trim trailing spaces
            while (!line.empty() && line.back().is_space)
                line.pop_back();
            if (line.empty()) return;

            emit_line(line, x0, lh, quote_bar, infobox_bg,
                      first_line ? hanging_prefix : "", prefix_font);
            line.clear();
            line_w = 0;
            first_line = false;
        };

        for (size_t i = 0; i < tokens.size(); i++)
        {
            const InlineToken &tok = tokens[i];
            if (tok.is_space)
            {
                if (line.empty())
                    continue; // never start a wrapped line with a space
                if (line_w + tok.width <= max_w)
                {
                    line.push_back(tok);
                    line_w += tok.width;
                }
                else
                {
                    flush_line();
                }
                continue;
            }

            if (line_w + tok.width <= max_w)
            {
                line.push_back(tok);
                line_w += tok.width;
            }
            else if (!line.empty() && tok.width <= max_w)
            {
                flush_line();
                line.push_back(tok);
                line_w = tok.width;
            }
            else if (tok.is_math)
            {
                if (!line.empty()) flush_line();
                line.push_back(tok);
                line_w = tok.width;
                flush_line();
            }
            else
            {
                // Word itself is wider than max_w: split at UTF-8 boundaries
                if (!line.empty())
                    flush_line();

                size_t pos = 0;
                while (pos < tok.text.size())
                {
                    size_t chunk_end = pos;
                    std::string piece;
                    while (chunk_end < tok.text.size())
                    {
                        size_t nxt = utf8_next_char(tok.text, chunk_end);
                        std::string cand = tok.text.substr(pos, nxt - pos);
                        int cw = measure_text(fonts, tok.font, cand);
                        if (cw > max_w && !piece.empty())
                            break;
                        piece = cand;
                        chunk_end = nxt;
                        if (cw >= max_w)
                            break;
                    }
                    if (piece.empty()) break;

                    InlineToken sub = tok;
                    sub.text = piece;
                    sub.width = measure_text(fonts, tok.font, piece);
                    line.push_back(sub);
                    line_w = sub.width;
                    pos = chunk_end;
                    if (pos < tok.text.size())
                        flush_line();
                }
            }
        }

        if (!line.empty())
            flush_line();
    }

    // Wrap tokens into lines of max_w without immediately emitting (for multi-column table/infobox cells)
    void wrap_tokens_to_lines(const std::vector<InlineToken> &tokens, int max_w,
                              std::vector<std::vector<InlineToken> > &out_lines)
    {
        out_lines.clear();
        if (max_w < 40) max_w = 40;
        std::vector<InlineToken> line;
        int line_w = 0;

        auto push_line = [&]() {
            while (!line.empty() && line.back().is_space)
                line.pop_back();
            if (!line.empty())
                out_lines.push_back(line);
            line.clear();
            line_w = 0;
        };

        for (size_t i = 0; i < tokens.size(); i++)
        {
            const InlineToken &tok = tokens[i];
            if (tok.is_space)
            {
                if (line.empty()) continue;
                if (line_w + tok.width <= max_w)
                {
                    line.push_back(tok);
                    line_w += tok.width;
                }
                else
                {
                    push_line();
                }
                continue;
            }
            if (line_w + tok.width <= max_w)
            {
                line.push_back(tok);
                line_w += tok.width;
            }
            else if (!line.empty() && tok.width <= max_w)
            {
                push_line();
                line.push_back(tok);
                line_w = tok.width;
            }
            else if (tok.is_math)
            {
                if (!line.empty()) push_line();
                line.push_back(tok);
                line_w = tok.width;
                push_line();
            }
            else
            {
                if (!line.empty()) push_line();
                size_t pos = 0;
                while (pos < tok.text.size())
                {
                    size_t chunk_end = pos;
                    std::string piece;
                    while (chunk_end < tok.text.size())
                    {
                        size_t nxt = utf8_next_char(tok.text, chunk_end);
                        std::string cand = tok.text.substr(pos, nxt - pos);
                        int cw = measure_text(fonts, tok.font, cand);
                        if (cw > max_w && !piece.empty()) break;
                        piece = cand;
                        chunk_end = nxt;
                        if (cw >= max_w) break;
                    }
                    if (piece.empty()) break;
                    InlineToken sub = tok;
                    sub.text = piece;
                    sub.width = measure_text(fonts, tok.font, piece);
                    line.push_back(sub);
                    line_w = sub.width;
                    pos = chunk_end;
                    if (pos < tok.text.size()) push_line();
                }
            }
        }
        if (!line.empty()) push_line();
    }

    // Emit pre-wrapped token lines at an explicit (x, y) position without advancing cur_y
    void emit_cell_lines(const std::vector<std::vector<InlineToken> > &lines, int cell_x, int start_y, int lh)
    {
        LayoutPage &pg = cur_page();
        int text_axis = calc_text_axis(lh);
        for (size_t li = 0; li < lines.size(); li++)
        {
            const std::vector<InlineToken> &lt = lines[li];
            int ly = start_y + (int)li * lh;
            int x = cell_x;
            size_t i = 0;
            while (i < lt.size())
            {
                const InlineToken &first = lt[i];
                if (first.is_math)
                {
                    int my = ly + text_axis - first.math_box.axis_y;
                    blit_math_box(pg, first.math_box, x, my);
                    if (first.is_link)
                    {
                        PageLinkHitbox hb;
                        hb.x = x - 3;
                        hb.y = my - 4;
                        hb.w = first.width + 6;
                        hb.h = first.math_box.height + 8;
                        hb.target_title = first.link_title;
                        hb.target_anchor = first.link_anchor;
                        pg.links.push_back(hb);
                    }
                    x += first.width;
                    i++;
                    continue;
                }

                if (first.is_cite)
                {
                    int cw = measure_text(fonts, FROLE_CITE, first.text);
                    if (cw <= 0) cw = first.width;
                    int cy = ly - s(2);

                    PageTextSeg seg;
                    seg.x = x + 1;
                    seg.y = cy;
                    seg.w = cw;
                    seg.h = lh;
                    seg.font = FROLE_CITE;
                    seg.color = first.color;
                    seg.underline = false;
                    seg.text = first.text;
                    pg.texts.push_back(seg);

                    PageCitationHitbox chb;
                    chb.x = x - s(6);
                    chb.y = ly - s(6);
                    chb.w = cw + s(12);
                    chb.h = lh + s(10);
                    chb.cite_id = first.link_anchor;
                    chb.label = first.text;
                    pg.citations.push_back(chb);

                    x += cw + 2;
                    i++;
                    continue;
                }

                std::string merged = first.text;
                int seg_w = first.width;
                size_t j = i + 1;
                while (j < lt.size())
                {
                    const InlineToken &nxt = lt[j];
                    if (!nxt.is_math &&
                        !nxt.is_cite &&
                        nxt.font == first.font &&
                        nxt.color == first.color &&
                        nxt.is_link == first.is_link &&
                        nxt.link_title == first.link_title &&
                        nxt.link_anchor == first.link_anchor)
                    {
                        merged += nxt.text;
                        seg_w += nxt.width;
                        j++;
                    }
                    else break;
                }
                int exact_w = measure_text(fonts, first.font, merged);
                if (exact_w <= 0) exact_w = seg_w;

                PageTextSeg seg;
                seg.x = x;
                seg.y = ly;
                seg.w = exact_w;
                seg.h = lh;
                seg.font = first.font;
                seg.color = first.color;
                seg.underline = first.is_link;
                seg.text = merged;
                pg.texts.push_back(seg);

                if (first.is_link)
                {
                    PageLinkHitbox hb;
                    hb.x = x - 3;
                    hb.y = ly - 4;
                    hb.w = exact_w + 6;
                    hb.h = lh + 8;
                    hb.target_title = first.link_title;
                    hb.target_anchor = first.link_anchor;
                    pg.links.push_back(hb);
                }
                x += exact_w;
                i = j;
            }
        }
    }

    // Emit a tappable expand / collapse bar for an infobox or table group
    void emit_toggle_bar(int group_id, const std::string &label)
    {
        int bar_h = std::max(s(44), fonts.body_lh + s(12));
        ensure_space(bar_h + s(8));

        LayoutPage &pg = cur_page();
        int bg = color_mode ? 0x00E6EFF8 : 0x00EAEAEA;
        int border = color_mode ? 0x00336699 : 0x00555555;
        int fg = color_mode ? 0x001D4E89 : BLACK;

        PageRule fill = {area_x, cur_y, area_w, bar_h, bg};
        pg.rules.push_back(fill);
        PageRule top = {area_x, cur_y, area_w, 1, border};
        PageRule bot = {area_x, cur_y + bar_h - 1, area_w, 1, border};
        PageRule lft = {area_x, cur_y, 3, bar_h, border};
        PageRule rgt = {area_x + area_w - 1, cur_y, 1, bar_h, border};
        pg.rules.push_back(top);
        pg.rules.push_back(bot);
        pg.rules.push_back(lft);
        pg.rules.push_back(rgt);

        int tw = measure_text(fonts, FROLE_BOLD, label);
        int tx = area_x + std::max(s(12), (area_w - tw) / 2);
        int ty = cur_y + std::max(2, (bar_h - fonts.body_lh) / 2);

        PageTextSeg seg;
        seg.x = tx;
        seg.y = ty;
        seg.w = tw;
        seg.h = fonts.body_lh;
        seg.font = FROLE_BOLD;
        seg.color = fg;
        seg.underline = false;
        seg.text = label;
        pg.texts.push_back(seg);

        PageToggleHitbox thb;
        thb.x = area_x;
        thb.y = cur_y - 2;
        thb.w = area_w;
        thb.h = bar_h + 4;
        thb.group_id = group_id;
        pg.toggles.push_back(thb);

        cur_y += bar_h + s(12);
    }
};
} // namespace

ReaderFonts::ReaderFonts()
    : body(NULL), bold(NULL), italic(NULL), bold_italic(NULL), mono(NULL), math(NULL), cite(NULL),
      title(NULL), h1(NULL), h2(NULL), h3(NULL), caption(NULL),
      body_lh(34), title_lh(50), h1_lh(42), h2_lh(38), h3_lh(34), caption_lh(26)
{
}

ifont *ReaderFonts::get(FontRole r) const
{
    switch (r)
    {
    case FROLE_BOLD: return bold ? bold : body;
    case FROLE_ITALIC: return italic ? italic : body;
    case FROLE_BOLD_ITALIC: return bold_italic ? bold_italic : (bold ? bold : body);
    case FROLE_MONO: return mono ? mono : body;
    case FROLE_MATH: return math ? math : body;
    case FROLE_CITE: return cite ? cite : (caption ? caption : body);
    case FROLE_TITLE: return title ? title : (bold ? bold : body);
    case FROLE_H1: return h1 ? h1 : (bold ? bold : body);
    case FROLE_H2: return h2 ? h2 : (bold ? bold : body);
    case FROLE_H3: return h3 ? h3 : (bold ? bold : body);
    case FROLE_CAPTION: return caption ? caption : (italic ? italic : body);
    case FROLE_BODY:
    default: return body;
    }
}

int ReaderFonts::line_height(FontRole r) const
{
    switch (r)
    {
    case FROLE_TITLE: return title_lh;
    case FROLE_H1: return h1_lh;
    case FROLE_H2: return h2_lh;
    case FROLE_H3: return h3_lh;
    case FROLE_CAPTION: return caption_lh;
    default: return body_lh;
    }
}

void open_reader_fonts(ReaderFonts &f, int size_idx, bool use_serif, float ui_scale)
{
    close_reader_fonts(f);
    static const int BODY_SIZES[4] = {22, 26, 30, 36};
    if (size_idx < 0) size_idx = 0;
    if (size_idx > 3) size_idx = 3;
    if (ui_scale < 0.5f) ui_scale = 0.5f;
    if (ui_scale > 1.5f) ui_scale = 1.5f;

    auto sc_font = [ui_scale](int sz) {
        int v = (int)(sz * ui_scale + 0.5f);
        return std::max(12, v);
    };

    int bs = sc_font(BODY_SIZES[size_idx]);
    int title_sz = sc_font(BODY_SIZES[size_idx] + 12);
    int h1_sz    = sc_font(BODY_SIZES[size_idx] + 7);
    int h2_sz    = sc_font(BODY_SIZES[size_idx] + 3);
    int h3_sz    = sc_font(BODY_SIZES[size_idx] + 1);
    int mono_sz  = sc_font(std::max(16, BODY_SIZES[size_idx] - 3));
    int cap_sz   = sc_font(std::max(16, BODY_SIZES[size_idx] - 5));
    int cite_sz  = sc_font(std::max(13, (BODY_SIZES[size_idx] * 72) / 100));

    const char *reg_p = use_serif ? "LiberationSerif" : "LiberationSans";
    const char *reg_f = use_serif ? "LiberationSerif-Regular" : "LiberationSans-Regular";
    const char *bld_p = use_serif ? "LiberationSerif-Bold" : "LiberationSans-Bold";
    const char *ita_p = use_serif ? "LiberationSerif-Italic" : "LiberationSans-Italic";
    const char *bit_p = use_serif ? "LiberationSerif-BoldItalic" : "LiberationSans-BoldItalic";

    f.body        = open_font_fallback(reg_p, reg_f, "LiberationSans", bs);
    f.bold        = open_font_fallback(bld_p, "LiberationSans-Bold", reg_p, bs);
    f.italic      = open_font_fallback(ita_p, "LiberationSans-Italic", reg_p, bs);
    f.bold_italic = open_font_fallback(bit_p, bld_p, reg_p, bs);
    f.mono        = open_font_fallback("DejaVuSansMono", "LiberationMono", reg_p, mono_sz);
    f.math        = open_font_fallback("DejaVuSans", "DejaVuSansMono", reg_p, bs);
    f.cite        = open_font_fallback("LiberationSans", "DejaVuSans", reg_p, cite_sz);
    f.title       = open_font_fallback("LiberationSans-Bold", bld_p, reg_p, title_sz);
    f.h1          = open_font_fallback("LiberationSans-Bold", bld_p, reg_p, h1_sz);
    f.h2          = open_font_fallback("LiberationSans-Bold", bld_p, reg_p, h2_sz);
    f.h3          = open_font_fallback("LiberationSans-Bold", bld_p, reg_p, h3_sz);
    f.caption     = open_font_fallback(ita_p, reg_p, "LiberationSans", cap_sz);
    open_math_fonts(f.math_fonts, bs);

    f.body_lh    = (int)(bs * 1.42);
    f.title_lh   = (int)(title_sz * 1.30);
    f.h1_lh      = (int)(h1_sz * 1.35);
    f.h2_lh      = (int)(h2_sz * 1.35);
    f.h3_lh      = (int)(h3_sz * 1.35);
    f.caption_lh = (int)(cap_sz * 1.35);
}

void close_reader_fonts(ReaderFonts &f)
{
    if (f.body) CloseFont(f.body);
    if (f.bold) CloseFont(f.bold);
    if (f.italic) CloseFont(f.italic);
    if (f.bold_italic) CloseFont(f.bold_italic);
    if (f.mono) CloseFont(f.mono);
    if (f.math) CloseFont(f.math);
    if (f.cite) CloseFont(f.cite);
    if (f.title) CloseFont(f.title);
    if (f.h1) CloseFont(f.h1);
    if (f.h2) CloseFont(f.h2);
    if (f.h3) CloseFont(f.h3);
    if (f.caption) CloseFont(f.caption);
    close_math_fonts(f.math_fonts);
    f = ReaderFonts();
}

void paginate_article(const ParsedArticle &article, const ReaderFonts &fonts,
                      int area_x, int area_y, int area_w, int area_h,
                      bool show_images, bool color_mode, float ui_scale,
                      const std::set<int> &expanded_groups, PaginatedDoc &out_doc)
{
    Paginator p(fonts, area_x, area_y, area_w, area_h, color_mode, ui_scale, out_doc);
    int link_col = color_mode ? 0x000050DD : BLACK;

    // Index collapsible groups by id for O(1) lookup
    std::map<int, const CollapsibleGroup *> group_map;
    for (size_t g = 0; g < article.groups.size(); g++)
        group_map[article.groups[g].id] = &article.groups[g];

    // Article display title header on page 1
    {
        std::vector<TextRun> tr;
        TextRun r;
        r.text = article.display_title.empty() ? article.title : article.display_title;
        r.style = STYLE_BOLD;
        tr.push_back(r);
        std::vector<InlineToken> toks;
        tokenize_runs(tr, fonts, FROLE_TITLE, true, BLACK, link_col, toks);
        p.layout_tokens(toks, 0, 0, fonts.title_lh, "", FROLE_TITLE, false, false);

        p.cur_y += p.s(6);
        PageRule hr = {area_x, p.cur_y, area_w, 2, color_mode ? 0x001D4E89 : BLACK};
        p.cur_page().rules.push_back(hr);
        p.cur_y += p.s(18);
    }

    for (size_t i = 0; i < article.blocks.size(); i++)
    {
        const DocBlock &b = article.blocks[i];

        if (b.type == BLOCK_IMAGE)
        {
            if (!show_images || b.image_url.empty())
                continue;

            int img_max_w = std::min(area_w - p.s(24), p.s(620));
            int img_box_h = std::min(p.s(340), area_h / 2);

            std::vector<InlineToken> cap_toks;
            int cap_h = 0;
            if (!b.caption.empty())
            {
                TextRun cr;
                cr.text = b.caption;
                cr.style = STYLE_ITALIC;
                std::vector<TextRun> cruns(1, cr);
                tokenize_runs(cruns, fonts, FROLE_CAPTION, true, 0x00333333, link_col, cap_toks);
                cap_h = fonts.caption_lh * 2 + p.s(8);
            }

            p.add_space(p.s(10));
            p.ensure_space(img_box_h + cap_h + p.s(16));

            PageImageSlot slot;
            slot.x = area_x + (area_w - img_max_w) / 2;
            slot.y = p.cur_y;
            slot.w = img_max_w;
            slot.h = img_box_h;
            slot.url = b.image_url;
            slot.caption = b.caption;
            p.cur_page().images.push_back(slot);
            p.cur_y += img_box_h + p.s(8);

            if (!cap_toks.empty())
            {
                p.layout_tokens(cap_toks, p.s(20), p.s(20), fonts.caption_lh, "", FROLE_CAPTION, false, false);
            }
            p.add_space(p.s(14));
            continue;
        }

        if (b.type == BLOCK_HEADING)
        {
            FontRole hrole = (b.level <= 1) ? FROLE_H1 : (b.level == 2 ? FROLE_H2 : FROLE_H3);
            int hlh = fonts.line_height(hrole);

            p.add_space(b.level <= 1 ? p.s(22) : p.s(14));
            p.ensure_space(hlh + fonts.body_lh * 2 + p.s(12));

            if (!b.anchor.empty())
                out_doc.anchor_to_page[b.anchor] = p.cur_page_idx();

            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, hrole, true, BLACK, link_col, toks);
            p.layout_tokens(toks, 0, 0, hlh, "", hrole, false, false);

            if (b.level <= 1)
            {
                PageRule hr = {area_x, p.cur_y + 2, area_w, 1, color_mode ? 0x007799BB : 0x00888888};
                p.cur_page().rules.push_back(hr);
                p.cur_y += p.s(10);
            }
            else
            {
                p.cur_y += p.s(6);
            }
            continue;
        }

        if (b.type == BLOCK_PARAGRAPH)
        {
            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, FROLE_BODY, false, BLACK, link_col, toks, area_w, color_mode, ui_scale);
            p.layout_tokens(toks, 0, 0, fonts.body_lh, "", FROLE_BODY, false, false);
            p.add_space(p.s(12));
            continue;
        }

        if (b.type == BLOCK_LIST_ITEM)
        {
            if (!b.anchor.empty())
            {
                p.ensure_space(fonts.body_lh);
                p.doc.anchor_to_page[b.anchor] = p.cur_page_idx();
            }
            int indent = p.s(36) + b.level * p.s(28);
            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, FROLE_BODY, false, BLACK, link_col, toks,
                          std::max(p.s(120), area_w - indent), color_mode, ui_scale);
            p.layout_tokens(toks, indent, 0, fonts.body_lh, b.bullet, FROLE_BOLD, false, false);
            p.add_space(p.s(6));
            continue;
        }

        if (b.type == BLOCK_QUOTE)
        {
            p.add_space(p.s(6));
            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, FROLE_BODY, false, 0x00222222, link_col, toks,
                          std::max(p.s(120), area_w - p.s(46)), color_mode, ui_scale);
            p.layout_tokens(toks, p.s(30), p.s(16), fonts.body_lh, "", FROLE_BODY, true, false);
            p.add_space(p.s(12));
            continue;
        }

        if (b.type == BLOCK_NOTE)
        {
            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, FROLE_CAPTION, true, 0x00444444, link_col, toks);
            p.layout_tokens(toks, p.s(12), p.s(12), fonts.caption_lh, "", FROLE_CAPTION, false, false);
            p.add_space(p.s(10));
            continue;
        }

        if (b.type == BLOCK_PRE)
        {
            p.add_space(p.s(6));
            std::vector<InlineToken> toks;
            tokenize_runs(b.runs, fonts, FROLE_MONO, true, 0x00111111, link_col, toks);
            p.layout_tokens(toks, p.s(18), p.s(12), fonts.body_lh - 2, "", FROLE_MONO, true, false);
            p.add_space(p.s(12));
            continue;
        }

        if (b.type == BLOCK_MATH)
        {
            p.add_space(p.s(8));
            int pad_x = p.s(12);
            int pad_y = p.s(8);
            int max_w = std::max(p.s(120), area_w - 2 * pad_x);

            // Preferred path: true 2D MathML box-layout renderer, centered cleanly on the page
            // (same typography & rendering as inline formulas, no colored box)
            MathRenderResult mres;
            if (!b.mathml.empty() &&
                layout_mathml_2d(b.mathml, fonts.math_fonts, max_w, color_mode, ui_scale, mres))
            {
                int rh = mres.height + 2 * pad_y;
                p.ensure_space(rh);

                LayoutPage &pg = p.cur_page();
                int ox = area_x + pad_x + std::max(0, (max_w - mres.width) / 2);
                int oy = p.cur_y + pad_y;
                p.blit_math_box(pg, mres, ox, oy);

                p.cur_y += rh;
                p.add_space(p.s(10));
                continue;
            }

            // Fallback path for non-MathML equations (e.g. legacy LaTeX-only snippets)
            std::string full_math;
            for (size_t r = 0; r < b.runs.size(); r++)
                full_math += b.runs[r].text;

            std::vector<std::vector<InlineToken> > all_lines;
            size_t pos = 0;
            while (pos < full_math.size())
            {
                size_t nl = full_math.find('\n', pos);
                std::string raw_line = (nl == std::string::npos) ? full_math.substr(pos) : full_math.substr(pos, nl - pos);
                raw_line = trim_whitespace(raw_line);
                if (!raw_line.empty())
                {
                    TextRun lr;
                    lr.text = raw_line;
                    lr.style = STYLE_MATH;
                    std::vector<TextRun> lruns(1, lr);
                    std::vector<InlineToken> toks;
                    tokenize_runs(lruns, fonts, FROLE_MATH, true, BLACK, link_col, toks, max_w, color_mode, ui_scale);
                    std::vector<std::vector<InlineToken> > wrapped;
                    p.wrap_tokens_to_lines(toks, max_w, wrapped);
                    for (size_t wi = 0; wi < wrapped.size(); wi++)
                        all_lines.push_back(wrapped[wi]);
                }
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }

            if (!all_lines.empty())
            {
                int rh = (int)all_lines.size() * fonts.body_lh + 2 * pad_y;
                p.ensure_space(rh);

                int start_x = area_x + pad_x;
                if (all_lines.size() == 1)
                {
                    int lw = 0;
                    for (size_t k = 0; k < all_lines[0].size(); k++) lw += all_lines[0][k].width;
                    if (lw < max_w)
                        start_x = area_x + (area_w - lw) / 2;
                }
                p.emit_cell_lines(all_lines, start_x, p.cur_y + pad_y, fonts.body_lh);
                p.cur_y += rh;
            }
            p.add_space(p.s(10));
            continue;
        }

        // ---- Infobox group (aligned 2-column key/value table + expand/collapse) ----
        if (b.type == BLOCK_INFOBOX_TITLE || b.type == BLOCK_INFOBOX_SUBHEADER || b.type == BLOCK_INFOBOX_ROW)
        {
            int gid = b.group_id;
            size_t end_i = i;
            while (end_i + 1 < article.blocks.size() &&
                   article.blocks[end_i + 1].group_id == gid &&
                   (article.blocks[end_i + 1].type == BLOCK_INFOBOX_TITLE ||
                    article.blocks[end_i + 1].type == BLOCK_INFOBOX_SUBHEADER ||
                    article.blocks[end_i + 1].type == BLOCK_INFOBOX_ROW))
            {
                end_i++;
            }

            const CollapsibleGroup *grp = group_map.count(gid) ? group_map[gid] : NULL;
            bool is_expanded = (expanded_groups.count(gid) != 0);
            int max_rows = (grp && !is_expanded && grp->total_rows > grp->preview_rows)
                               ? grp->preview_rows : 9999;

            int accent = color_mode ? 0x00336699 : 0x00555555;
            int hdr_bg = color_mode ? 0x00DCE6F2 : 0x00E4E4E4;
            int sub_bg = color_mode ? 0x00EBF1F8 : 0x00EFEFEF;
            int row_bg1 = color_mode ? 0x00F8FAFC : 0x00F9F9F9;
            int row_bg2 = WHITE;
            int sep_col = color_mode ? 0x00CBD6E2 : 0x00CCCCCC;

            int pad_x = p.s(12);
            int pad_y = p.s(6);
            int row_lh = std::max(18, fonts.body_lh - 3);
            int key_col_w = std::max(p.s(130), (area_w - 3 * pad_x) / 3);
            int val_col_x = area_x + pad_x + key_col_w + pad_x;
            int val_col_w = std::max(p.s(140), area_w - key_col_w - 3 * pad_x);

            p.add_space(p.s(8));

            int rendered_rows = 0;
            for (size_t bi = i; bi <= end_i; bi++)
            {
                const DocBlock &ib = article.blocks[bi];
                if (ib.type == BLOCK_INFOBOX_TITLE)
                {
                    std::vector<InlineToken> toks;
                    tokenize_runs(ib.runs, fonts, FROLE_BOLD, true, BLACK, link_col, toks);
                    std::vector<std::vector<InlineToken> > lines;
                    p.wrap_tokens_to_lines(toks, area_w - 2 * pad_x, lines);
                    if (lines.empty()) continue;
                    int rh = (int)lines.size() * row_lh + 2 * pad_y;
                    p.ensure_space(rh + row_lh);

                    LayoutPage &pg = p.cur_page();
                    pg.rules.push_back({area_x, p.cur_y, area_w, rh, hdr_bg});
                    pg.rules.push_back({area_x, p.cur_y, area_w, 2, accent});
                    pg.rules.push_back({area_x, p.cur_y, 3, rh, accent});
                    pg.rules.push_back({area_x + area_w - 1, p.cur_y, 1, rh, sep_col});
                    pg.rules.push_back({area_x, p.cur_y + rh - 1, area_w, 1, sep_col});
                    p.emit_cell_lines(lines, area_x + pad_x, p.cur_y + pad_y, row_lh);
                    p.cur_y += rh;
                }
                else if (ib.type == BLOCK_INFOBOX_SUBHEADER)
                {
                    if (ib.row_in_group >= max_rows) continue;
                    std::vector<InlineToken> toks;
                    tokenize_runs(ib.runs, fonts, FROLE_BOLD, true, color_mode ? 0x001D4E89 : BLACK, link_col, toks);
                    std::vector<std::vector<InlineToken> > lines;
                    p.wrap_tokens_to_lines(toks, area_w - 2 * pad_x, lines);
                    if (lines.empty()) continue;
                    int rh = (int)lines.size() * row_lh + 2 * pad_y;
                    p.ensure_space(rh);

                    LayoutPage &pg = p.cur_page();
                    pg.rules.push_back({area_x, p.cur_y, area_w, rh, sub_bg});
                    pg.rules.push_back({area_x, p.cur_y, 3, rh, accent});
                    pg.rules.push_back({area_x + area_w - 1, p.cur_y, 1, rh, sep_col});
                    pg.rules.push_back({area_x, p.cur_y + rh - 1, area_w, 1, sep_col});
                    p.emit_cell_lines(lines, area_x + pad_x, p.cur_y + pad_y, row_lh);
                    p.cur_y += rh;
                    rendered_rows++;
                }
                else if (ib.type == BLOCK_INFOBOX_ROW)
                {
                    if (ib.row_in_group >= max_rows) continue;
                    TextRun kr;
                    kr.text = ib.label;
                    kr.style = STYLE_BOLD;
                    std::vector<TextRun> kruns(1, kr);
                    std::vector<InlineToken> ktoks, vtoks;
                    tokenize_runs(kruns, fonts, FROLE_BOLD, true, BLACK, link_col, ktoks, key_col_w, color_mode, ui_scale);
                    tokenize_runs(ib.runs, fonts, FROLE_BODY, false, BLACK, link_col, vtoks, val_col_w, color_mode, ui_scale);

                    std::vector<std::vector<InlineToken> > klines, vlines;
                    p.wrap_tokens_to_lines(ktoks, key_col_w, klines);
                    p.wrap_tokens_to_lines(vtoks, val_col_w, vlines);
                    int nlines = std::max(1, (int)std::max(klines.size(), vlines.size()));
                    int rh = nlines * row_lh + 2 * pad_y;
                    p.ensure_space(rh);

                    LayoutPage &pg = p.cur_page();
                    int bg = (rendered_rows % 2 == 0) ? row_bg1 : row_bg2;
                    pg.rules.push_back({area_x, p.cur_y, area_w, rh, bg});
                    pg.rules.push_back({area_x, p.cur_y, 3, rh, accent});
                    pg.rules.push_back({val_col_x - pad_x / 2, p.cur_y, 1, rh, sep_col});
                    pg.rules.push_back({area_x + area_w - 1, p.cur_y, 1, rh, sep_col});
                    pg.rules.push_back({area_x, p.cur_y + rh - 1, area_w, 1, sep_col});

                    p.emit_cell_lines(klines, area_x + pad_x, p.cur_y + pad_y, row_lh);
                    p.emit_cell_lines(vlines, val_col_x, p.cur_y + pad_y, row_lh);
                    p.cur_y += rh;
                    rendered_rows++;
                }
            }

            if (grp && grp->total_rows > grp->preview_rows)
            {
                char lbl[80];
                if (!is_expanded)
                    snprintf(lbl, sizeof(lbl), "+ Show all %d infobox rows (%d hidden)",
                             grp->total_rows, grp->total_rows - grp->preview_rows);
                else
                    snprintf(lbl, sizeof(lbl), "- Collapse infobox");
                p.emit_toggle_bar(gid, lbl);
            }
            else
            {
                p.add_space(p.s(12));
            }

            i = end_i;
            continue;
        }

        // ---- Data Table group (real multi-column layout + card fallback + expand/collapse) ----
        if (b.type == BLOCK_TABLE_TITLE || b.type == BLOCK_TABLE_ROW)
        {
            int gid = b.group_id;
            size_t end_i = i;
            while (end_i + 1 < article.blocks.size() &&
                   article.blocks[end_i + 1].group_id == gid &&
                   (article.blocks[end_i + 1].type == BLOCK_TABLE_TITLE ||
                    article.blocks[end_i + 1].type == BLOCK_TABLE_ROW))
            {
                end_i++;
            }

            const CollapsibleGroup *grp = group_map.count(gid) ? group_map[gid] : NULL;
            bool is_expanded = (expanded_groups.count(gid) != 0);
            int max_rows = (grp && !is_expanded && grp->total_rows > grp->preview_rows)
                               ? grp->preview_rows : 9999;

            // Collect table rows in this group to compute column count & smart widths
            int max_cols = 0;
            std::vector<const DocBlock *> visible_rows;
            const DocBlock *title_blk = NULL;
            for (size_t bi = i; bi <= end_i; bi++)
            {
                const DocBlock &tb = article.blocks[bi];
                if (tb.type == BLOCK_TABLE_TITLE)
                    title_blk = &tb;
                else if (tb.type == BLOCK_TABLE_ROW && tb.row_in_group < max_rows)
                {
                    visible_rows.push_back(&tb);
                    if ((int)tb.cells.size() > max_cols)
                        max_cols = (int)tb.cells.size();
                }
            }

            int accent = color_mode ? 0x00336699 : 0x00555555;
            int hdr_bg = color_mode ? 0x00DDE6F0 : 0x00E4E4E4;
            int zebra_bg = color_mode ? 0x00F6F9FC : 0x00F6F6F6;
            int border_col = color_mode ? 0x00B8C7D6 : 0x00BBBBBB;
            int pad_x = p.s(8);
            int pad_y = p.s(5);
            int row_lh = std::max(18, fonts.body_lh - 4);

            p.add_space(p.s(8));

            if (title_blk && !title_blk->runs.empty())
            {
                std::vector<InlineToken> toks;
                tokenize_runs(title_blk->runs, fonts, FROLE_BOLD, true, BLACK, link_col, toks);
                p.layout_tokens(toks, 0, 0, fonts.body_lh, "", FROLE_BOLD, false, false);
                p.cur_y += p.s(4);
            }

            if (max_cols >= 2 && max_cols <= 5)
            {
                // Compute proportional column widths from average/p80 content width
                std::vector<int> col_pref((size_t)max_cols, p.s(60));
                for (size_t ri = 0; ri < visible_rows.size() && ri < 24; ri++)
                {
                    const DocBlock *rb = visible_rows[ri];
                    for (size_t ci = 0; ci < rb->cells.size(); ci++)
                    {
                        std::string plain;
                        for (size_t r = 0; r < rb->cells[ci].runs.size(); r++)
                            plain += rb->cells[ci].runs[r].text;
                        int mw = measure_text(fonts, FROLE_BODY, plain) + 2 * pad_x;
                        if (mw > area_w / 2) mw = area_w / 2;
                        if (mw > col_pref[ci]) col_pref[ci] = mw;
                    }
                }

                int sum_pref = 0;
                for (int ci = 0; ci < max_cols; ci++) sum_pref += col_pref[(size_t)ci];
                if (sum_pref <= 0) sum_pref = 1;

                int min_col_w = std::max(p.s(64), area_w / (max_cols * 2));
                std::vector<int> col_w((size_t)max_cols, min_col_w);
                int assigned = 0;
                for (int ci = 0; ci < max_cols; ci++)
                {
                    int w = (int)((long long)area_w * col_pref[(size_t)ci] / sum_pref);
                    if (w < min_col_w) w = min_col_w;
                    col_w[(size_t)ci] = w;
                    assigned += w;
                }
                // Normalize widths to fit area_w exactly
                if (assigned != area_w)
                {
                    double factor = (double)area_w / (double)assigned;
                    int total_now = 0;
                    for (int ci = 0; ci < max_cols - 1; ci++)
                    {
                        col_w[(size_t)ci] = std::max(p.s(48), (int)(col_w[(size_t)ci] * factor));
                        total_now += col_w[(size_t)ci];
                    }
                    col_w[(size_t)(max_cols - 1)] = std::max(p.s(48), area_w - total_now);
                }

                for (size_t ri = 0; ri < visible_rows.size(); ri++)
                {
                    const DocBlock *rb = visible_rows[ri];
                    bool all_hdr = !rb->cells.empty();
                    for (size_t ci = 0; ci < rb->cells.size(); ci++)
                        if (!rb->cells[ci].is_header) { all_hdr = false; break; }

                    int ncols = (int)rb->cells.size();
                    std::vector<std::vector<std::vector<InlineToken> > > wrapped((size_t)ncols);
                    int max_lines = 1;

                    for (int ci = 0; ci < ncols; ci++)
                    {
                        int cw = (ci < max_cols) ? col_w[(size_t)ci] : col_w.back();
                        // If this row has fewer cells than max_cols (colspan), let the last cell span the remaining width
                        if (ci == ncols - 1 && ncols < max_cols)
                        {
                            for (int k = ci + 1; k < max_cols; k++)
                                cw += col_w[(size_t)k];
                        }
                        std::vector<InlineToken> ctoks;
                        int cell_inner_w = std::max(p.s(32), cw - 2 * pad_x);
                        tokenize_runs(rb->cells[(size_t)ci].runs, fonts, FROLE_BODY, false, BLACK, link_col, ctoks,
                                      cell_inner_w, color_mode, ui_scale);
                        p.wrap_tokens_to_lines(ctoks, cell_inner_w, wrapped[(size_t)ci]);
                        if ((int)wrapped[(size_t)ci].size() > max_lines)
                            max_lines = (int)wrapped[(size_t)ci].size();
                    }

                    int rh = max_lines * row_lh + 2 * pad_y;
                    p.ensure_space(rh);

                    LayoutPage &pg = p.cur_page();
                    int bg = all_hdr ? hdr_bg : ((ri % 2 == 1) ? zebra_bg : WHITE);
                    pg.rules.push_back({area_x, p.cur_y, area_w, rh, bg});
                    if (ri == 0)
                        pg.rules.push_back({area_x, p.cur_y, area_w, all_hdr ? 2 : 1, accent});
                    pg.rules.push_back({area_x, p.cur_y, 1, rh, border_col});
                    pg.rules.push_back({area_x + area_w - 1, p.cur_y, 1, rh, border_col});
                    pg.rules.push_back({area_x, p.cur_y + rh - 1, area_w, all_hdr ? 2 : 1,
                                        all_hdr ? accent : border_col});

                    int cx = area_x;
                    for (int ci = 0; ci < ncols; ci++)
                    {
                        if (ci > 0)
                            pg.rules.push_back({cx, p.cur_y, 1, rh, border_col});
                        p.emit_cell_lines(wrapped[(size_t)ci], cx + pad_x, p.cur_y + pad_y, row_lh);
                        int cw = (ci < max_cols) ? col_w[(size_t)ci] : col_w.back();
                        if (ci == ncols - 1 && ncols < max_cols)
                        {
                            for (int k = ci + 1; k < max_cols; k++)
                                cw += col_w[(size_t)k];
                        }
                        cx += cw;
                    }
                    p.cur_y += rh;
                }
            }
            else
            {
                // Single-column or ultra-wide (>=6 columns): structured card rows pairing column headers with values
                std::vector<std::string> col_headers;
                if (!visible_rows.empty())
                {
                    const DocBlock *first_row = visible_rows[0];
                    bool first_is_hdr = !first_row->cells.empty();
                    for (size_t ci = 0; ci < first_row->cells.size(); ci++)
                        if (!first_row->cells[ci].is_header) { first_is_hdr = false; break; }
                    if (first_is_hdr && first_row->cells.size() >= 6)
                    {
                        for (size_t ci = 0; ci < first_row->cells.size(); ci++)
                        {
                            std::string h;
                            for (size_t r = 0; r < first_row->cells[ci].runs.size(); r++)
                                h += first_row->cells[ci].runs[r].text;
                            col_headers.push_back(trim_whitespace(h));
                        }
                    }
                }

                size_t start_r = col_headers.empty() ? 0 : 1;
                for (size_t ri = start_r; ri < visible_rows.size(); ri++)
                {
                    const DocBlock *rb = visible_rows[ri];
                    std::vector<TextRun> card_runs;
                    if (!col_headers.empty() && rb->cells.size() > 1)
                    {
                        for (size_t ci = 0; ci < rb->cells.size(); ci++)
                        {
                            if (rb->cells[ci].runs.empty()) continue;
                            if (!card_runs.empty())
                            {
                                TextRun sep;
                                sep.text = "  |  ";
                                card_runs.push_back(sep);
                            }
                            if (ci < col_headers.size() && !col_headers[ci].empty())
                            {
                                TextRun hr;
                                hr.text = col_headers[ci] + ": ";
                                hr.style = STYLE_BOLD;
                                card_runs.push_back(hr);
                            }
                            for (size_t r = 0; r < rb->cells[ci].runs.size(); r++)
                                card_runs.push_back(rb->cells[ci].runs[r]);
                        }
                    }
                    else
                    {
                        card_runs = rb->runs;
                    }

                    std::vector<InlineToken> toks;
                    tokenize_runs(card_runs, fonts, FROLE_BODY, false, 0x00222222, link_col, toks,
                                  std::max(p.s(120), area_w - p.s(20)), color_mode, ui_scale);
                    p.layout_tokens(toks, p.s(10), p.s(10), row_lh, "", FROLE_BODY, false, true);
                    p.add_space(p.s(3));
                }
            }

            if (grp && grp->total_rows > grp->preview_rows)
            {
                char lbl[80];
                if (!is_expanded)
                    snprintf(lbl, sizeof(lbl), "+ Show all %d table rows (%d hidden)",
                             grp->total_rows, grp->total_rows - grp->preview_rows);
                else
                    snprintf(lbl, sizeof(lbl), "- Collapse table");
                p.emit_toggle_bar(gid, lbl);
            }
            else
            {
                p.add_space(p.s(12));
            }

            i = end_i;
            continue;
        }
    }

    if (out_doc.pages.empty())
        out_doc.pages.push_back(LayoutPage());
}

namespace
{
void draw_image_slot_result(const PageImageSlot &slot, ibitmap *bmp, const ReaderFonts &fonts)
{
    FillArea(slot.x, slot.y, slot.w, slot.h, WHITE);
    if (bmp)
    {
        int bx = slot.x + (slot.w - bmp->width) / 2;
        int by = slot.y + (slot.h - bmp->height) / 2;
        DrawBitmap(bx, by, bmp);
        DrawRect(bx - 1, by - 1, bmp->width + 2, bmp->height + 2, 0x00888888);
    }
    else
    {
        FillArea(slot.x, slot.y, slot.w, slot.h, 0x00F4F4F4);
        DrawRect(slot.x, slot.y, slot.w, slot.h, 0x00AAAAAA);
        SetFont(fonts.get(FROLE_CAPTION), 0x00555555);
        DrawTextRect(slot.x + 12, slot.y, slot.w - 24, slot.h,
                     tr("[Image unavailable]"), ALIGN_CENTER | VALIGN_MIDDLE);
    }
}
} // namespace

namespace
{
uint32_t decode_utf8_cp(const std::string &s, size_t &pos)
{
    unsigned char c = (unsigned char)s[pos];
    if (c < 0x80)
    {
        pos++;
        return c;
    }
    if ((c & 0xE0) == 0xC0 && pos + 1 < s.size())
    {
        uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)((unsigned char)s[pos + 1] & 0x3F);
        pos += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && pos + 2 < s.size())
    {
        uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                      ((uint32_t)((unsigned char)s[pos + 1] & 0x3F) << 6) |
                      (uint32_t)((unsigned char)s[pos + 2] & 0x3F);
        pos += 3;
        return cp;
    }
    if ((c & 0xF8) == 0xF0 && pos + 3 < s.size())
    {
        uint32_t cp = ((uint32_t)(c & 0x07) << 18) |
                      ((uint32_t)((unsigned char)s[pos + 1] & 0x3F) << 12) |
                      ((uint32_t)((unsigned char)s[pos + 2] & 0x3F) << 6) |
                      (uint32_t)((unsigned char)s[pos + 3] & 0x3F);
        pos += 4;
        return cp;
    }
    pos++;
    return c;
}

uint32_t fold_cp_lower(uint32_t cp)
{
    // Normalize spaces / non-breaking spaces to ASCII space
    if (cp == '\t' || cp == '\n' || cp == '\r' || cp == 0x00A0 ||
        cp == 0x2009 || cp == 0x202F)
        return ' ';
    // ASCII A-Z
    if (cp >= 'A' && cp <= 'Z')
        return cp + 32;
    // Latin-1 Supplement uppercase
    if ((cp >= 0x00C0 && cp <= 0x00D6) || (cp >= 0x00D8 && cp <= 0x00DE))
        return cp + 0x20;
    // Latin Extended-A (Czech, Slovak, Polish, etc.)
    if (cp >= 0x0100 && cp <= 0x017F)
    {
        if (cp == 0x0178) return 0x00FF; // Ÿ -> ÿ
        if ((cp <= 0x0136 && (cp & 1) == 0) ||
            (cp >= 0x0139 && cp <= 0x0147 && (cp & 1) == 1) ||
            (cp >= 0x014A && cp <= 0x0176 && (cp & 1) == 0) ||
            (cp >= 0x0179 && cp <= 0x017D && (cp & 1) == 1))
            return cp + 1;
    }
    // Greek uppercase
    if ((cp >= 0x0391 && cp <= 0x03A1) || (cp >= 0x03A3 && cp <= 0x03AB))
        return cp + 0x20;
    // Cyrillic uppercase
    if (cp >= 0x0410 && cp <= 0x042F)
        return cp + 0x20;
    if (cp >= 0x0400 && cp <= 0x040F)
        return cp + 0x50;
    return cp;
}

struct StreamChar
{
    uint32_t cp;
    int seg_idx;       // -1 for synthetic inter-segment space
    size_t byte_start;
    size_t byte_end;
};

void build_folded_query(const std::string &q, std::vector<uint32_t> &out)
{
    out.clear();
    size_t pos = 0;
    bool prev_space = true;
    while (pos < q.size())
    {
        uint32_t cp = fold_cp_lower(decode_utf8_cp(q, pos));
        if (cp == ' ')
        {
            if (!prev_space)
            {
                out.push_back(' ');
                prev_space = true;
            }
        }
        else
        {
            out.push_back(cp);
            prev_space = false;
        }
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
}
bool is_word_cp(uint32_t cp)
{
    if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9'))
        return true;
    if (cp == '\'' || cp == 0x2019 || cp == '-')
        return true;
    // Non-ASCII letters (Latin accents, Greek, Cyrillic, CJK, etc.) excluding common punctuation ranges
    if (cp >= 0x00C0 && cp != 0x00D7 && cp != 0x00F7 &&
        !(cp >= 0x2000 && cp <= 0x206F) && // General Punctuation
        !(cp >= 0x2190 && cp <= 0x2BFF) && // Arrows/Math/Box/Symbols
        !(cp >= 0x3000 && cp <= 0x303F))   // CJK punctuation
        return true;
    return false;
}

bool is_edge_trim_cp(uint32_t cp)
{
    return (cp == '\'' || cp == 0x2019 || cp == '-');
}
} // namespace

bool find_word_at_point(const LayoutPage &page, const ReaderFonts &fonts,
                        int x, int y, PageWordHit &out_hit)
{
    // 1. Find the text segment under (x, y), allowing gentle touch tolerance
    int best_seg = -1;
    int best_dist = 1000000;
    for (size_t i = 0; i < page.texts.size(); i++)
    {
        const PageTextSeg &seg = page.texts[i];
        if (seg.text.empty() || seg.font == FROLE_CITE) continue;
        int sx0 = seg.x;
        int sy0 = seg.y;
        int sx1 = seg.x + std::max(seg.w, 8);
        int sy1 = seg.y + std::max(seg.h, 12);

        int dx = 0;
        if (x < sx0) dx = sx0 - x;
        else if (x > sx1) dx = x - sx1;
        int dy = 0;
        if (y < sy0) dy = sy0 - y;
        else if (y > sy1) dy = y - sy1;

        if (dx <= 14 && dy <= 14)
        {
            int d = dx * dx + dy * dy;
            if (d < best_dist)
            {
                best_dist = d;
                best_seg = (int)i;
            }
        }
    }
    if (best_seg < 0)
        return false;

    const PageTextSeg &seg = page.texts[(size_t)best_seg];

    // 2. Tokenize the segment into words and measure each token's horizontal span
    struct WordSpan
    {
        size_t b0;
        size_t b1;
        int wx0;
        int wx1;
    };
    std::vector<WordSpan> spans;

    size_t pos = 0;
    while (pos < seg.text.size())
    {
        size_t start = pos;
        uint32_t cp = decode_utf8_cp(seg.text, pos);
        if (!is_word_cp(cp)) continue;

        size_t end = pos;
        while (pos < seg.text.size())
        {
            size_t next_p = pos;
            uint32_t ncp = decode_utf8_cp(seg.text, next_p);
            if (!is_word_cp(ncp)) break;
            pos = next_p;
            end = pos;
        }

        // Trim leading/trailing hyphens or apostrophes
        size_t tb0 = start;
        while (tb0 < end)
        {
            size_t np = tb0;
            uint32_t c = decode_utf8_cp(seg.text, np);
            if (!is_edge_trim_cp(c)) break;
            tb0 = np;
        }
        size_t tb1 = end;
        while (tb1 > tb0)
        {
            // Step back one UTF-8 char
            size_t prev = tb1 - 1;
            while (prev > tb0 && (((unsigned char)seg.text[prev] & 0xC0) == 0x80))
                prev--;
            size_t np = prev;
            uint32_t c = decode_utf8_cp(seg.text, np);
            if (!is_edge_trim_cp(c)) break;
            tb1 = prev;
        }
        if (tb1 <= tb0) continue;

        int pre_w = (tb0 > 0) ? measure_text(fonts, seg.font, seg.text.substr(0, tb0)) : 0;
        int tok_w = measure_text(fonts, seg.font, seg.text.substr(tb0, tb1 - tb0));
        if (tok_w < 4) tok_w = 4;

        WordSpan ws = {tb0, tb1, seg.x + pre_w, seg.x + pre_w + tok_w};
        spans.push_back(ws);
    }

    if (spans.empty())
        return false;

    int chosen = -1;
    int best_dx = 1000000;
    for (size_t i = 0; i < spans.size(); i++)
    {
        int dx = 0;
        if (x < spans[i].wx0) dx = spans[i].wx0 - x;
        else if (x > spans[i].wx1) dx = x - spans[i].wx1;
        if (dx < best_dx)
        {
            best_dx = dx;
            chosen = (int)i;
        }
    }
    if (chosen < 0 || best_dx > 28)
        return false;

    const WordSpan &w = spans[(size_t)chosen];
    out_hit.word = seg.text.substr(w.b0, w.b1 - w.b0);
    out_hit.rect.x = w.wx0 - 2;
    out_hit.rect.y = seg.y - 1;
    out_hit.rect.w = (w.wx1 - w.wx0) + 4;
    out_hit.rect.h = seg.h + 2;
    return !out_hit.word.empty();
}

void find_in_paginated_doc(const PaginatedDoc &doc, const ReaderFonts &fonts,
                           const std::string &query,
                           std::vector<ArticleFindMatch> &out_matches)
{
    out_matches.clear();
    std::vector<uint32_t> qcps;
    build_folded_query(query, qcps);
    if (qcps.empty())
        return;

    for (size_t pi = 0; pi < doc.pages.size(); pi++)
    {
        const LayoutPage &pg = doc.pages[pi];
        if (pg.texts.empty()) continue;

        std::vector<StreamChar> stream;
        stream.reserve(pg.texts.size() * 16);

        for (size_t si = 0; si < pg.texts.size(); si++)
        {
            const PageTextSeg &seg = pg.texts[si];
            if (seg.text.empty()) continue;

            // Insert a synthetic space between segments that are not horizontally touching on the same line
            if (!stream.empty() && stream.back().cp != ' ')
            {
                bool same_line_touching = false;
                if (si > 0)
                {
                    const PageTextSeg &prev = pg.texts[si - 1];
                    int dy = abs(seg.y - prev.y);
                    int gap_x = seg.x - (prev.x + prev.w);
                    if (dy <= std::max(2, prev.h / 2) && gap_x >= -2 && gap_x <= 2)
                        same_line_touching = true;
                }
                if (!same_line_touching)
                {
                    StreamChar sp = {' ', -1, 0, 0};
                    stream.push_back(sp);
                }
            }

            size_t pos = 0;
            while (pos < seg.text.size())
            {
                size_t b0 = pos;
                uint32_t cp = fold_cp_lower(decode_utf8_cp(seg.text, pos));
                size_t b1 = pos;
                if (cp == ' ')
                {
                    if (!stream.empty() && stream.back().cp != ' ')
                    {
                        StreamChar sc = {' ', (int)si, b0, b1};
                        stream.push_back(sc);
                    }
                }
                else
                {
                    StreamChar sc = {cp, (int)si, b0, b1};
                    stream.push_back(sc);
                }
            }
        }

        if (stream.size() < qcps.size())
            continue;

        size_t qlen = qcps.size();
        size_t i = 0;
        while (i + qlen <= stream.size())
        {
            bool ok = true;
            for (size_t k = 0; k < qlen; k++)
            {
                if (stream[i + k].cp != qcps[k])
                {
                    ok = false;
                    break;
                }
            }
            if (!ok)
            {
                i++;
                continue;
            }

            // Build exact highlight rects for every segment span covered by [i, i + qlen)
            ArticleFindMatch match;
            match.page = (int)pi;

            int cur_seg = -1;
            size_t span_b0 = 0;
            size_t span_b1 = 0;

            auto flush_span = [&]() {
                if (cur_seg < 0 || span_b1 <= span_b0) return;
                const PageTextSeg &seg = pg.texts[(size_t)cur_seg];
                if (span_b1 > seg.text.size()) span_b1 = seg.text.size();
                int prefix_w = (span_b0 > 0)
                                   ? measure_text(fonts, seg.font, seg.text.substr(0, span_b0))
                                   : 0;
                int match_w = (span_b0 == 0 && span_b1 == seg.text.size() && seg.w > 0)
                                  ? seg.w
                                  : measure_text(fonts, seg.font, seg.text.substr(span_b0, span_b1 - span_b0));
                if (match_w < 4) match_w = 4;

                FindHighlightRect hr;
                hr.x = seg.x + prefix_w - 2;
                hr.y = seg.y - 1;
                hr.w = match_w + 4;
                hr.h = seg.h + 2;

                // Merge adjacent highlight boxes on the same line (e.g. phrase spanning styled spans)
                if (!match.rects.empty())
                {
                    FindHighlightRect &prev_r = match.rects.back();
                    if (abs(prev_r.y - hr.y) <= 3 &&
                        hr.x >= prev_r.x - 4 &&
                        hr.x <= prev_r.x + prev_r.w + 16)
                    {
                        int right = std::max(prev_r.x + prev_r.w, hr.x + hr.w);
                        int bottom = std::max(prev_r.y + prev_r.h, hr.y + hr.h);
                        prev_r.x = std::min(prev_r.x, hr.x);
                        prev_r.y = std::min(prev_r.y, hr.y);
                        prev_r.w = right - prev_r.x;
                        prev_r.h = bottom - prev_r.y;
                        cur_seg = -1;
                        return;
                    }
                }
                match.rects.push_back(hr);
                cur_seg = -1;
            };

            for (size_t k = 0; k < qlen; k++)
            {
                const StreamChar &sc = stream[i + k];
                if (sc.seg_idx < 0)
                {
                    flush_span();
                    continue;
                }
                if (sc.seg_idx != cur_seg)
                {
                    flush_span();
                    cur_seg = sc.seg_idx;
                    span_b0 = sc.byte_start;
                    span_b1 = sc.byte_end;
                }
                else
                {
                    span_b1 = sc.byte_end;
                }
            }
            flush_span();

            if (!match.rects.empty())
                out_matches.push_back(match);

            i += qlen;
        }
    }
}

void render_layout_page(const LayoutPage &page, const ReaderFonts &fonts,
                        bool allow_image_network, bool color_mode,
                        bool defer_uncached, int *out_pending_count,
                        const std::vector<ArticleFindMatch> *find_matches,
                        int active_find_idx, int current_page_idx,
                        const FindHighlightRect *dict_highlight)
{
    if (out_pending_count) *out_pending_count = 0;

    // 1. Background rules / fills / dividers
    for (size_t i = 0; i < page.rules.size(); i++)
    {
        const PageRule &r = page.rules[i];
        FillArea(r.x, r.y, r.w, r.h, r.color);
    }

    // 1b. Find-in-article highlight boxes (drawn behind text so glyphs stay crisp)
    if (find_matches && current_page_idx >= 0)
    {
        for (size_t mi = 0; mi < find_matches->size(); mi++)
        {
            const ArticleFindMatch &m = (*find_matches)[mi];
            if (m.page != current_page_idx) continue;
            bool is_cur = ((int)mi == active_find_idx);
            int fill_col = color_mode
                               ? (is_cur ? 0x00FFBE2E : 0x00FFF088)
                               : (is_cur ? 0x00C4C4C4 : 0x00E0E0E0);
            int bd_col = color_mode
                             ? (is_cur ? 0x00CC4400 : 0x00CCA800)
                             : (is_cur ? BLACK : 0x00888888);
            for (size_t ri = 0; ri < m.rects.size(); ri++)
            {
                const FindHighlightRect &hr = m.rects[ri];
                FillArea(hr.x, hr.y, hr.w, hr.h, fill_col);
                DrawRect(hr.x, hr.y, hr.w, hr.h, bd_col);
                if (is_cur && hr.w > 4 && hr.h > 4)
                    DrawRect(hr.x + 1, hr.y + 1, hr.w - 2, hr.h - 2, bd_col);
            }
        }
    }

    // 1c. Active dictionary lookup word highlight
    if (dict_highlight && dict_highlight->w > 0 && dict_highlight->h > 0)
    {
        int fill_col = color_mode ? 0x00CFE5FF : 0x00D0D0D0;
        int bd_col = color_mode ? 0x000050DD : BLACK;
        FillArea(dict_highlight->x, dict_highlight->y, dict_highlight->w, dict_highlight->h, fill_col);
        DrawRect(dict_highlight->x, dict_highlight->y, dict_highlight->w, dict_highlight->h, bd_col);
        if (dict_highlight->w > 4 && dict_highlight->h > 4)
            DrawRect(dict_highlight->x + 1, dict_highlight->y + 1,
                     dict_highlight->w - 2, dict_highlight->h - 2, bd_col);
    }

    // 2. Images (cached images draw immediately; uncached ones can show a crisp loading placeholder)
    int total_pending = 0;
    if (defer_uncached)
    {
        for (size_t i = 0; i < page.images.size(); i++)
            if (!image_is_cached_locally(page.images[i].url))
                total_pending++;
    }

    int pending_idx = 0;
    for (size_t i = 0; i < page.images.size(); i++)
    {
        const PageImageSlot &slot = page.images[i];
        if (defer_uncached && !image_is_cached_locally(slot.url))
        {
            pending_idx++;
            if (out_pending_count) (*out_pending_count)++;

            int bg = color_mode ? 0x00F2F6FB : 0x00F4F4F4;
            int bd = color_mode ? 0x009BB4CE : 0x00999999;
            int fg = color_mode ? 0x002B5C9E : 0x00444444;
            FillArea(slot.x, slot.y, slot.w, slot.h, bg);
            DrawRect(slot.x, slot.y, slot.w, slot.h, bd);
            DrawRect(slot.x + 1, slot.y + 1, slot.w - 2, slot.h - 2, bd);

            char msg[96];
            if (total_pending > 1)
                snprintf(msg, sizeof(msg), tr("Loading image %d / %d..."), pending_idx, total_pending);
            else
                snprintf(msg, sizeof(msg), "%s", tr("Loading image..."));

            SetFont(fonts.get(FROLE_CAPTION), fg);
            DrawTextRect(slot.x + 12, slot.y, slot.w - 24, slot.h,
                         msg, ALIGN_CENTER | VALIGN_MIDDLE);
            continue;
        }

        ibitmap *bmp = image_memcache_get_or_load(slot.url, slot.w - 8, slot.h - 8,
                                                  allow_image_network, color_mode);
        draw_image_slot_result(slot, bmp, fonts);
    }

    // 3. Text segments + subtle underlines for wikilinks
    int uline_col = color_mode ? 0x000066EE : 0x00444444;
    for (size_t i = 0; i < page.texts.size(); i++)
    {
        const PageTextSeg &seg = page.texts[i];
        ifont *f = fonts.get(seg.font);
        if (!f) continue;
        SetFont(f, seg.color);
        DrawString(seg.x, seg.y, seg.text.c_str());

        if (seg.underline && seg.w > 2)
        {
            int uy = seg.y + (seg.h * 4) / 5;
            for (int xx = seg.x; xx < seg.x + seg.w; xx += 4)
            {
                int dot_w = std::min(2, seg.x + seg.w - xx);
                FillArea(xx, uy, dot_w, 2, uline_col);
            }
        }
    }

    // 4. 2D Math vector strokes (stretchy parentheses, radicals, braces) & positioned glyphs
    for (size_t i = 0; i < page.math_lines.size(); i++)
    {
        const MathLineDraw &l = page.math_lines[i];
        DrawLine(l.x1, l.y1, l.x2, l.y2, l.color);
        if (l.thickness >= 2)
        {
            int dx = abs(l.x2 - l.x1);
            int dy = abs(l.y2 - l.y1);
            if (dy >= dx)
                DrawLine(l.x1 + 1, l.y1, l.x2 + 1, l.y2, l.color);
            else
                DrawLine(l.x1, l.y1 + 1, l.x2, l.y2 + 1, l.color);
        }
    }
    for (size_t i = 0; i < page.math_texts.size(); i++)
    {
        const MathTextDraw &t = page.math_texts[i];
        if (!t.font || t.text.empty()) continue;
        SetFont(t.font, t.color);
        DrawString(t.x, t.y, t.text.c_str());
    }
}

void load_and_render_pending_images(const LayoutPage &page, const ReaderFonts &fonts,
                                    bool color_mode)
{
    for (size_t i = 0; i < page.images.size(); i++)
    {
        const PageImageSlot &slot = page.images[i];
        if (image_is_cached_locally(slot.url))
            continue;

        ibitmap *bmp = image_memcache_get_or_load(slot.url, slot.w - 8, slot.h - 8,
                                                  true, color_mode);
        draw_image_slot_result(slot, bmp, fonts);
        PartialUpdate(slot.x - 2, slot.y - 2, slot.w + 4, slot.h + 4);
    }
}
