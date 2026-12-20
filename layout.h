#ifndef WIKI_READER_LAYOUT_H
#define WIKI_READER_LAYOUT_H

#include "html_parser.h"
#include "inkview.h"
#include "math_layout.h"

#include <map>
#include <set>
#include <string>
#include <vector>

enum FontRole
{
    FROLE_BODY = 0,
    FROLE_BOLD,
    FROLE_ITALIC,
    FROLE_BOLD_ITALIC,
    FROLE_MONO,
    FROLE_MATH,
    FROLE_CITE,
    FROLE_TITLE,
    FROLE_H1,
    FROLE_H2,
    FROLE_H3,
    FROLE_CAPTION
};

struct ReaderFonts
{
    ifont *body;
    ifont *bold;
    ifont *italic;
    ifont *bold_italic;
    ifont *mono;
    ifont *math;
    ifont *cite;
    ifont *title;
    ifont *h1;
    ifont *h2;
    ifont *h3;
    ifont *caption;
    MathFontSet math_fonts;

    int body_lh;
    int title_lh;
    int h1_lh;
    int h2_lh;
    int h3_lh;
    int caption_lh;

    ReaderFonts();
    ifont *get(FontRole r) const;
    int line_height(FontRole r) const;
};

struct PageTextSeg
{
    int x;
    int y;
    int w;
    int h;
    FontRole font;
    int color;
    bool underline;
    std::string text;
};

struct PageRule
{
    int x;
    int y;
    int w;
    int h;
    int color;
};

struct PageImageSlot
{
    int x;
    int y;
    int w;
    int h;
    std::string url;
    std::string caption;
};

struct PageLinkHitbox
{
    int x;
    int y;
    int w;
    int h;
    std::string target_title;
    std::string target_anchor;
};

struct PageToggleHitbox
{
    int x;
    int y;
    int w;
    int h;
    int group_id;
};

struct PageCitationHitbox
{
    int x;
    int y;
    int w;
    int h;
    std::string cite_id;
    std::string label;
};

struct LayoutPage
{
    std::vector<PageRule> rules;
    std::vector<PageTextSeg> texts;
    std::vector<MathTextDraw> math_texts;
    std::vector<MathLineDraw> math_lines;
    std::vector<PageImageSlot> images;
    std::vector<PageLinkHitbox> links;
    std::vector<PageToggleHitbox> toggles;
    std::vector<PageCitationHitbox> citations;
};

struct FindHighlightRect
{
    int x;
    int y;
    int w;
    int h;
};

struct ArticleFindMatch
{
    int page;
    std::vector<FindHighlightRect> rects;
};

struct PageWordHit
{
    std::string word;
    FindHighlightRect rect;
};

struct PaginatedDoc
{
    std::vector<LayoutPage> pages;
    std::map<std::string, int> anchor_to_page;
};

void open_reader_fonts(ReaderFonts &f, int size_idx, bool use_serif, float ui_scale = 1.0f);
void close_reader_fonts(ReaderFonts &f);

void paginate_article(const ParsedArticle &article, const ReaderFonts &fonts,
                      int area_x, int area_y, int area_w, int area_h,
                      bool show_images, bool color_mode, float ui_scale,
                      const std::set<int> &expanded_groups, PaginatedDoc &out_doc);

void find_in_paginated_doc(const PaginatedDoc &doc, const ReaderFonts &fonts,
                           const std::string &query,
                           std::vector<ArticleFindMatch> &out_matches);

bool find_word_at_point(const LayoutPage &page, const ReaderFonts &fonts,
                        int x, int y, PageWordHit &out_hit);

void render_layout_page(const LayoutPage &page, const ReaderFonts &fonts,
                        bool allow_image_network, bool color_mode,
                        bool defer_uncached = false, int *out_pending_count = NULL,
                        const std::vector<ArticleFindMatch> *find_matches = NULL,
                        int active_find_idx = -1, int current_page_idx = -1,
                        const FindHighlightRect *dict_highlight = NULL);

void load_and_render_pending_images(const LayoutPage &page, const ReaderFonts &fonts,
                                    bool color_mode);

#endif // WIKI_READER_LAYOUT_H
