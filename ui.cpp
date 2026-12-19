#include "ui.h"
#include "app.h"
#include "image_loader.h"
#include "utils.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
struct LangPreset
{
    const char *code;
    const char *label;
};

static const LangPreset HOME_LANG_PRESETS[] = {
    {"en", "English (en)"},
    {"cs", "Čeština (cs)"},
    {"sk", "Slovenčina (sk)"},
    {"de", "Deutsch (de)"},
    {"fr", "Français (fr)"},
    {"es", "Español (es)"},
    {"pl", "Polski (pl)"},
    {"it", "Italiano (it)"},
    {"uk", "Українська (uk)"},
    {"ja", "日本語 (ja)"}
};
static const int HOME_LANG_PRESET_COUNT = (int)(sizeof(HOME_LANG_PRESETS) / sizeof(HOME_LANG_PRESETS[0]));

void draw_button(int x, int y, int w, int h, const char *label, bool active,
                 bool disabled = false, int active_color_override = -1)
{
    int accent = (active_color_override >= 0)
                     ? active_color_override
                     : (g_app.settings.color_mode ? 0x001D4E89 : BLACK);
    int bg = active ? accent : (disabled ? 0x00F4F4F4 : WHITE);
    int fg = active ? WHITE : (disabled ? 0x00999999 : BLACK);
    int border = disabled ? 0x00BBBBBB : (active ? accent : (g_app.settings.color_mode ? 0x00334455 : BLACK));

    FillArea(x, y, w, h, bg);
    DrawRect(x, y, w, h, border);
    if (active)
        DrawRect(x + 1, y + 1, w - 2, h - 2, accent);

    SetFont(active ? g_app.font_bold : g_app.font_regular, fg);
    DrawTextRect(x + 6, y, w - 12, h, label, ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
}

void draw_badge(int x, int y, int w, int h, const char *label)
{
    int bg = g_app.settings.color_mode ? 0x00E6EFF8 : 0x00ECECEC;
    int border = g_app.settings.color_mode ? 0x00336699 : 0x00555555;
    int fg = g_app.settings.color_mode ? 0x001D4E89 : BLACK;
    FillArea(x, y, w, h, bg);
    DrawRect(x, y, w, h, border);
    SetFont(g_app.font_small, fg);
    DrawTextRect(x + 2, y, w - 4, h, label, ALIGN_CENTER | VALIGN_MIDDLE);
}

void draw_footer_pagination(int cur_page, int total_pages, const char *extra_left = NULL)
{
    int y = g_app.height - UI_FOOTER_H;
    FillArea(0, y, g_app.width, UI_FOOTER_H, WHITE);
    FillArea(0, y, g_app.width, 2, BLACK);

    int btn_w = std::min(190, g_app.width / 4);
    int btn_h = UI_FOOTER_H - 20;
    int by = y + 10;

    if (total_pages < 1) total_pages = 1;
    draw_button(20, by, btn_w, btn_h, "< Prev", false, cur_page <= 0);
    draw_button(g_app.width - btn_w - 20, by, btn_w, btn_h, "Next >", false, cur_page >= total_pages - 1);

    char buf[96];
    if (extra_left && extra_left[0])
        snprintf(buf, sizeof(buf), "%s  |  Page %d / %d", extra_left, cur_page + 1, total_pages);
    else
        snprintf(buf, sizeof(buf), "Page %d / %d", cur_page + 1, total_pages);

    SetFont(g_app.font_regular, BLACK);
    DrawTextRect(btn_w + 30, y, g_app.width - 2 * btn_w - 60, UI_FOOTER_H, buf, ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
}

int home_list_y()
{
    return UI_HEADER_H + UI_SEARCH_H + UI_TABS_H;
}

int home_row_height()
{
    return (g_app.home_tab == TAB_SEARCH) ? 114 : 90;
}

int home_rows_per_page()
{
    int avail = g_app.height - home_list_y() - UI_FOOTER_H;
    int r = avail / home_row_height();
    return r > 0 ? r : 1;
}

int home_item_count()
{
    if (g_app.home_tab == TAB_SEARCH) return (int)g_app.search_results.size();
    if (g_app.home_tab == TAB_SAVED)  return (int)g_app.saved_list.size();
    return (int)g_app.history_list.size();
}

int home_total_pages()
{
    int cnt = home_item_count();
    int rpp = home_rows_per_page();
    int tp = (cnt + rpp - 1) / rpp;
    return tp > 0 ? tp : 1;
}

int overlay_row_height() { return 74; }

int overlay_rows_per_page()
{
    int avail = g_app.height - UI_HEADER_H - UI_FOOTER_H;
    int r = avail / overlay_row_height();
    return r > 0 ? r : 1;
}

// ============================================================================
// Screen Renderers
// ============================================================================
void draw_home_screen()
{
    ClearScreen();

    // 1. Header bar
    FillArea(0, 0, g_app.width, UI_HEADER_H, WHITE);
    FillArea(0, UI_HEADER_H - 2, g_app.width, 2, BLACK);

    SetFont(g_app.font_title, BLACK);
    DrawTextRect(24, 0, g_app.width - 320, UI_HEADER_H, "WikiReader", ALIGN_LEFT | VALIGN_MIDDLE);

    int exit_w = 108;
    int lang_w = 136;
    int btn_h = 52;
    int by = (UI_HEADER_H - btn_h) / 2;

    std::string lang_lbl = "Lang: " + to_upper_ascii(g_app.settings.lang);
    draw_button(g_app.width - exit_w - lang_w - 36, by, lang_w, btn_h, lang_lbl.c_str(), false);
    draw_button(g_app.width - exit_w - 20, by, exit_w, btn_h, "Exit", false);

    // 2. Search bar
    int sy = UI_HEADER_H;
    int sbtn_w = 148;
    int input_x = 20;
    int input_y = sy + 12;
    int input_h = UI_SEARCH_H - 24;
    int input_w = g_app.width - sbtn_w - 52;

    FillArea(input_x, input_y, input_w, input_h, 0x00F6F6F6);
    DrawRect(input_x, input_y, input_w, input_h, BLACK);
    DrawRect(input_x + 1, input_y + 1, input_w - 2, input_h - 2, BLACK);

    if (g_app.last_search_query.empty())
    {
        SetFont(g_app.font_regular, 0x00666666);
        DrawTextRect(input_x + 16, input_y, input_w - 32, input_h,
                     "Tap to search Wikipedia...", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    else
    {
        SetFont(g_app.font_regular, BLACK);
        DrawTextRect(input_x + 16, input_y, input_w - 32, input_h,
                     g_app.last_search_query.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }

    draw_button(input_x + input_w + 12, input_y, sbtn_w, input_h, "Search", true);

    // 3. Tabs / Actions bar (5 buttons: Results | Saved | History | Random | Settings)
    int ty = UI_HEADER_H + UI_SEARCH_H;
    FillArea(0, ty, g_app.width, UI_TABS_H, WHITE);
    FillArea(0, ty + UI_TABS_H - 2, g_app.width, 2, 0x00888888);

    int pad = 16;
    int gap = 10;
    int bw = (g_app.width - 2 * pad - 4 * gap) / 5;
    int bh = UI_TABS_H - 14;
    int tby = ty + 6;

    char saved_lbl[48];
    snprintf(saved_lbl, sizeof(saved_lbl), "Saved (%d)", (int)g_app.saved_list.size());

    draw_button(pad + 0 * (bw + gap), tby, bw, bh, "Results", g_app.home_tab == TAB_SEARCH);
    draw_button(pad + 1 * (bw + gap), tby, bw, bh, saved_lbl, g_app.home_tab == TAB_SAVED);
    draw_button(pad + 2 * (bw + gap), tby, bw, bh, "History", g_app.home_tab == TAB_HISTORY);
    draw_button(pad + 3 * (bw + gap), tby, bw, bh, "Random", false);
    draw_button(pad + 4 * (bw + gap), tby, bw, bh, "Settings", false);

    // 4. List content
    int list_y = home_list_y();
    int rh = home_row_height();
    int rpp = home_rows_per_page();
    int total_items = home_item_count();
    int total_pages = home_total_pages();
    if (g_app.home_page >= total_pages) g_app.home_page = total_pages - 1;
    if (g_app.home_page < 0) g_app.home_page = 0;

    if (total_items == 0)
    {
        const char *empty_msg = "";
        if (g_app.home_tab == TAB_SEARCH)
            empty_msg = "Tap the search bar above to look up any Wikipedia topic,\nor tap Random to explore an article.";
        else if (g_app.home_tab == TAB_SAVED)
            empty_msg = "No saved offline articles yet.\nOpen any article and tap Save to keep it offline.";
        else
            empty_msg = "Your reading history is empty.";

        SetFont(g_app.font_regular, 0x00555555);
        DrawTextRect(48, list_y + 80, g_app.width - 96, 200, empty_msg, ALIGN_CENTER | VALIGN_TOP);
    }
    else
    {
        int start = g_app.home_page * rpp;
        int end = std::min(total_items, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            int row = idx - start;
            int ry = list_y + row * rh;

            FillArea(20, ry + rh - 1, g_app.width - 40, 1, 0x00CCCCCC);

            if (g_app.home_tab == TAB_SEARCH)
            {
                const WikiSearchResult &sr = g_app.search_results[(size_t)idx];
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(28, ry + 10, g_app.width - 56, 32, sr.title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                SetFont(g_app.font_small, 0x00444444);
                DrawTextRect(28, ry + 46, g_app.width - 56, rh - 54,
                             sr.snippet.empty() ? "(No preview snippet)" : sr.snippet.c_str(),
                             ALIGN_LEFT | VALIGN_TOP | DOTS);
            }
            else if (g_app.home_tab == TAB_SAVED)
            {
                const SavedArticleMeta &m = g_app.saved_list[(size_t)idx];
                int rm_w = 112;
                int rm_h = 46;
                int badge_w = 56;
                std::string lcode = to_upper_ascii(m.lang);

                draw_badge(24, ry + 14, badge_w, 30, lcode.c_str());

                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(24 + badge_w + 14, ry + 10, g_app.width - rm_w - badge_w - 80, 36,
                             m.display_title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                char meta[128];
                snprintf(meta, sizeof(meta), "Offline  |  Page %d  |  %s",
                         m.last_page + 1, format_timestamp(m.updated_at).c_str());
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(24 + badge_w + 14, ry + 48, g_app.width - rm_w - badge_w - 80, 30,
                             meta, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                draw_button(g_app.width - rm_w - 24, ry + (rh - rm_h) / 2, rm_w, rm_h, "Remove", false);
            }
            else // TAB_HISTORY
            {
                const HistoryItem &h = g_app.history_list[(size_t)idx];
                int badge_w = 56;
                std::string lcode = to_upper_ascii(h.lang);

                draw_badge(24, ry + 14, badge_w, 30, lcode.c_str());

                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(24 + badge_w + 14, ry + 10, g_app.width - badge_w - 64, 36,
                             h.display_title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                std::string ts = format_timestamp(h.visited_at);
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(24 + badge_w + 14, ry + 48, g_app.width - badge_w - 64, 30,
                             ts.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            }
        }
    }

    // 5. Footer pagination
    const char *tab_label = (g_app.home_tab == TAB_SEARCH) ? "Results" :
                            (g_app.home_tab == TAB_SAVED ? "Saved Offline" : "History");
    draw_footer_pagination(g_app.home_page, total_pages, tab_label);
}

void draw_article_screen()
{
    ClearScreen();

    // 1. Reader Top Bar (exact same height & button height as Home/Overlay headers)
    FillArea(0, 0, g_app.width, READER_TOP_H, WHITE);
    FillArea(0, READER_TOP_H - 2, g_app.width, 2, BLACK);

    int bh = 52;
    int by = (READER_TOP_H - bh) / 2;
    int back_w = 72;
    int fwd_w = 72;
    int home_w = 96;
    int save_w = 108;

    draw_button(14, by, back_w, bh, "<", false, false);
    draw_button(14 + back_w + 8, by, fwd_w, bh, ">", false, g_app.forward_stack.empty());

    int right_x = g_app.width - 14 - home_w;
    draw_button(right_x, by, home_w, bh, "Home", false);

    int save_x = right_x - 8 - save_w;
    int save_col = g_app.settings.color_mode ? 0x001B6B4A : BLACK;
    draw_button(save_x, by, save_w, bh, g_app.article_saved ? "Saved" : "Save", g_app.article_saved, false, save_col);

    int title_x = 14 + back_w + 8 + fwd_w + 14;
    int title_w = save_x - title_x - 14;
    if (title_w > 40)
    {
        std::string hdr = "[" + to_upper_ascii(g_app.raw_article.lang) + "] " + g_app.parsed_article.display_title;
        SetFont(g_app.font_bold, BLACK);
        DrawTextRect(title_x, 0, title_w, READER_TOP_H - 2, hdr.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }

    // 2. Article Page Content
    if (g_app.has_article && !g_app.paginated.pages.empty())
    {
        int p = g_app.article_page;
        if (p < 0) p = 0;
        if (p >= (int)g_app.paginated.pages.size()) p = (int)g_app.paginated.pages.size() - 1;
        g_app.article_page = p;

        render_layout_page(g_app.paginated.pages[(size_t)p], g_app.reader_fonts, true, g_app.settings.color_mode);
    }

    // 3. Reader Bottom Bar
    int bot_y = g_app.height - READER_BOT_H;
    FillArea(0, bot_y, g_app.width, READER_BOT_H, WHITE);
    FillArea(0, bot_y, g_app.width, 2, BLACK);

    int bbh = READER_BOT_H - 20;
    int bby = bot_y + 10;
    int pad = 14;
    int gap = 8;

    int nav_btn_w = 72;
    int page_lbl_w = 136;
    int right_nav_total = nav_btn_w * 2 + page_lbl_w + gap * 2;
    int left_avail = g_app.width - 2 * pad - right_nav_total - 14;
    int tool_w = std::max(72, (left_avail - 3 * gap) / 4);

    draw_button(pad + 0 * (tool_w + gap), bby, tool_w, bbh, "TOC", false, g_app.parsed_article.sections.empty());
    draw_button(pad + 1 * (tool_w + gap), bby, tool_w, bbh, "Aa", false);
    draw_button(pad + 2 * (tool_w + gap), bby, tool_w, bbh, "Lang", false, g_app.sorted_langlinks.empty());
    draw_button(pad + 3 * (tool_w + gap), bby, tool_w, bbh, "Search", false);

    int total_p = (int)g_app.paginated.pages.size();
    if (total_p < 1) total_p = 1;
    int nx_next = g_app.width - pad - nav_btn_w;
    int nx_lbl  = nx_next - gap - page_lbl_w;
    int nx_prev = nx_lbl - gap - nav_btn_w;

    draw_button(nx_prev, bby, nav_btn_w, bbh, "<", false, g_app.article_page <= 0);
    draw_button(nx_next, bby, nav_btn_w, bbh, ">", false, g_app.article_page >= total_p - 1);

    char pbuf[48];
    snprintf(pbuf, sizeof(pbuf), "%d / %d", g_app.article_page + 1, total_p);
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(nx_lbl, bby, page_lbl_w, bbh, pbuf, ALIGN_CENTER | VALIGN_MIDDLE);
}

void draw_toc_screen()
{
    ClearScreen();

    FillArea(0, 0, g_app.width, UI_HEADER_H, WHITE);
    FillArea(0, UI_HEADER_H - 2, g_app.width, 2, BLACK);
    draw_button(18, (UI_HEADER_H - 52) / 2, 116, 52, "< Back", false);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(152, 0, g_app.width - 180, UI_HEADER_H, "Table of Contents", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    int total = (int)g_app.parsed_article.sections.size() + 1; // +1 for "Top of Article"
    int rpp = overlay_rows_per_page();
    int total_pages = std::max(1, (total + rpp - 1) / rpp);
    if (g_app.toc_page >= total_pages) g_app.toc_page = total_pages - 1;
    if (g_app.toc_page < 0) g_app.toc_page = 0;

    int rh = overlay_row_height();
    int start = g_app.toc_page * rpp;
    int end = std::min(total, start + rpp);

    for (int idx = start; idx < end; idx++)
    {
        int ry = UI_HEADER_H + (idx - start) * rh;
        FillArea(20, ry + rh - 1, g_app.width - 40, 1, 0x00CCCCCC);

        if (idx == 0)
        {
            SetFont(g_app.font_bold, BLACK);
            DrawTextRect(28, ry, g_app.width - 140, rh, "0. Top of Article", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            SetFont(g_app.font_small, 0x00555555);
            DrawTextRect(g_app.width - 110, ry, 86, rh, "p. 1", ALIGN_RIGHT | VALIGN_MIDDLE);
        }
        else
        {
            const WikiSection &sec = g_app.parsed_article.sections[(size_t)(idx - 1)];
            int indent = 28 + std::min(sec.level - 1, 3) * 32;
            std::string label = sec.number.empty() ? sec.title : (sec.number + "  " + sec.title);

            SetFont(sec.level <= 1 ? g_app.font_bold : g_app.font_regular, BLACK);
            DrawTextRect(indent, ry, g_app.width - indent - 116, rh, label.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

            int pnum = -1;
            std::map<std::string, int>::const_iterator it = g_app.paginated.anchor_to_page.find(sec.anchor);
            if (it != g_app.paginated.anchor_to_page.end())
                pnum = it->second + 1;
            if (pnum > 0)
            {
                char pb[32];
                snprintf(pb, sizeof(pb), "p. %d", pnum);
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(g_app.width - 110, ry, 86, rh, pb, ALIGN_RIGHT | VALIGN_MIDDLE);
            }
        }
    }

    draw_footer_pagination(g_app.toc_page, total_pages, "Contents");
}

void draw_langs_screen()
{
    ClearScreen();

    FillArea(0, 0, g_app.width, UI_HEADER_H, WHITE);
    FillArea(0, UI_HEADER_H - 2, g_app.width, 2, BLACK);
    draw_button(18, (UI_HEADER_H - 52) / 2, 116, 52, "< Back", false);

    const char *hdr = g_app.langs_for_article ? "Article Languages" : "Wikipedia Language";
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(152, 0, g_app.width - 180, UI_HEADER_H, hdr, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    int rh = overlay_row_height();
    int rpp = overlay_rows_per_page();

    if (!g_app.langs_for_article)
    {
        int total = HOME_LANG_PRESET_COUNT + 1; // +1 for "Custom language code..."
        int total_pages = std::max(1, (total + rpp - 1) / rpp);
        if (g_app.langs_page >= total_pages) g_app.langs_page = total_pages - 1;
        if (g_app.langs_page < 0) g_app.langs_page = 0;

        int start = g_app.langs_page * rpp;
        int end = std::min(total, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            int ry = UI_HEADER_H + (idx - start) * rh;
            FillArea(20, ry + rh - 1, g_app.width - 40, 1, 0x00CCCCCC);

            if (idx < HOME_LANG_PRESET_COUNT)
            {
                bool active = (g_app.settings.lang == HOME_LANG_PRESETS[idx].code);
                if (active)
                    FillArea(16, ry + 4, g_app.width - 32, rh - 8, 0x00EFEFEF);

                SetFont(active ? g_app.font_bold : g_app.font_regular, BLACK);
                DrawTextRect(32, ry, g_app.width - 180, rh, HOME_LANG_PRESETS[idx].label, ALIGN_LEFT | VALIGN_MIDDLE);

                if (active)
                {
                    SetFont(g_app.font_bold, BLACK);
                    DrawTextRect(g_app.width - 160, ry, 130, rh, "[Active]", ALIGN_RIGHT | VALIGN_MIDDLE);
                }
            }
            else
            {
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(32, ry, g_app.width - 64, rh, "Other language code (e.g. nl, pt, sv)...", ALIGN_LEFT | VALIGN_MIDDLE);
            }
        }
        draw_footer_pagination(g_app.langs_page, total_pages, "Languages");
    }
    else
    {
        int total = (int)g_app.sorted_langlinks.size();
        int total_pages = std::max(1, (total + rpp - 1) / rpp);
        if (g_app.langs_page >= total_pages) g_app.langs_page = total_pages - 1;
        if (g_app.langs_page < 0) g_app.langs_page = 0;

        int start = g_app.langs_page * rpp;
        int end = std::min(total, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            const WikiLangLink &ll = g_app.sorted_langlinks[(size_t)idx];
            int ry = UI_HEADER_H + (idx - start) * rh;
            FillArea(20, ry + rh - 1, g_app.width - 40, 1, 0x00CCCCCC);

            int badge_w = 64;
            draw_badge(24, ry + (rh - 34) / 2, badge_w, 34, to_upper_ascii(ll.lang).c_str());

            std::string lbl = ll.autonym + "  -  " + ll.title;
            bool preferred = (ll.lang == "en" || ll.lang == "cs");
            SetFont(preferred ? g_app.font_bold : g_app.font_regular, BLACK);
            DrawTextRect(24 + badge_w + 16, ry, g_app.width - badge_w - 64, rh, lbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
        }
        draw_footer_pagination(g_app.langs_page, total_pages, "Translations");
    }
}

void draw_settings_screen()
{
    ClearScreen();

    FillArea(0, 0, g_app.width, UI_HEADER_H, WHITE);
    FillArea(0, UI_HEADER_H - 2, g_app.width, 2, BLACK);
    draw_button(18, (UI_HEADER_H - 52) / 2, 116, 52, "< Back", false);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(152, 0, g_app.width - 180, UI_HEADER_H, "Reading & App Settings", ALIGN_LEFT | VALIGN_MIDDLE);

    int y = UI_HEADER_H + 22;
    int pad = 32;
    int w = g_app.width - 2 * pad;
    int bh = 54;
    int gap = 12;
    int sec_gap = 22;

    // 1. Font Size
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(pad, y, w, 32, "Font Size", ALIGN_LEFT | VALIGN_MIDDLE);
    y += 38;
    const char *sz_labels[4] = {"Small", "Medium", "Large", "Extra Large"};
    int bw4 = (w - 3 * gap) / 4;
    for (int i = 0; i < 4; i++)
        draw_button(pad + i * (bw4 + gap), y, bw4, bh, sz_labels[i], g_app.settings.font_size_idx == i);
    y += bh + sec_gap;

    // 2. Typeface
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(pad, y, w, 32, "Typeface", ALIGN_LEFT | VALIGN_MIDDLE);
    y += 38;
    int bw2 = (w - gap) / 2;
    draw_button(pad, y, bw2, bh, "Serif (Book Style)", g_app.settings.use_serif);
    draw_button(pad + bw2 + gap, y, bw2, bh, "Sans-Serif (Clean)", !g_app.settings.use_serif);
    y += bh + sec_gap;

    // 3. Inline Images
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(pad, y, w, 32, "Inline Images", ALIGN_LEFT | VALIGN_MIDDLE);
    y += 38;
    draw_button(pad, y, bw2, bh, "Show Images", g_app.settings.show_images);
    draw_button(pad + bw2 + gap, y, bw2, bh, "Text Only (Fastest)", !g_app.settings.show_images);
    y += bh + sec_gap;

    // 4. Display Mode (RGB Color / Grayscale)
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(pad, y, w, 32, "Display Mode", ALIGN_LEFT | VALIGN_MIDDLE);
    y += 38;
    draw_button(pad, y, bw2, bh, "Color (RGB)", g_app.settings.color_mode);
    draw_button(pad + bw2 + gap, y, bw2, bh, "Grayscale", !g_app.settings.color_mode);
    y += bh + sec_gap;

    // 5. Default Language
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(pad, y, w, 32, "Default Wikipedia Language", ALIGN_LEFT | VALIGN_MIDDLE);
    y += 38;
    int bw3 = (w - 2 * gap) / 3;
    draw_button(pad, y, bw3, bh, "English (EN)", g_app.settings.lang == "en");
    draw_button(pad + bw3 + gap, y, bw3, bh, "Čeština (CS)", g_app.settings.lang == "cs");
    std::string other_lbl = (g_app.settings.lang != "en" && g_app.settings.lang != "cs")
                                ? ("Other (" + to_upper_ascii(g_app.settings.lang) + ")")
                                : "Other...";
    draw_button(pad + 2 * (bw3 + gap), y, bw3, bh, other_lbl.c_str(),
                g_app.settings.lang != "en" && g_app.settings.lang != "cs");
    y += bh + 28;

    // 6. Article / Storage Actions
    FillArea(pad, y, w, 1, 0x00AAAAAA);
    y += 18;

    if (g_app.return_state == STATE_ARTICLE && g_app.has_article)
    {
        draw_button(pad, y, w, bh, "Reload Current Article from Wikipedia", false);
        y += bh + 14;
    }

    draw_button(pad, y, bw2, bh, "Clear History", false);
    draw_button(pad + bw2 + gap, y, bw2, bh, "Clear Unsaved Cache", false);
    y += bh + 12;

    SetFont(g_app.font_small, 0x00555555);
    DrawTextRect(pad, y, w, 36,
                 "Note: Clearing cache keeps all your Saved Offline articles intact.",
                 ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
}

// ============================================================================
// Keyboard callbacks
// ============================================================================
void on_search_keyboard_done(char *text)
{
    if (!text)
    {
        ui_draw_current_screen(true);
        return;
    }
    std::string q = trim_whitespace(text);
    if (q.empty())
    {
        ui_draw_current_screen(true);
        return;
    }
    perform_search(q);
}

void on_custom_lang_keyboard_done(char *text)
{
    if (!text || !text[0])
    {
        ui_draw_current_screen(true);
        return;
    }
    g_app.settings.lang = sanitize_lang_code(text);
    storage_save_settings(g_app.settings);
    g_app.state = g_app.return_state;
    ui_draw_current_screen(true);
    Message(ICON_INFORMATION, "Language set",
            ("Active Wikipedia: " + g_app.settings.lang + ".wikipedia.org").c_str(), 2000);
}

// ============================================================================
// Tap handlers per screen
// ============================================================================
void handle_home_tap(int x, int y)
{
    // 1. Header
    if (y < UI_HEADER_H)
    {
        int exit_w = 108;
        int lang_w = 136;
        if (x >= g_app.width - exit_w - 20)
        {
            CloseApp();
            return;
        }
        if (x >= g_app.width - exit_w - lang_w - 36)
        {
            g_app.langs_for_article = false;
            g_app.langs_page = 0;
            g_app.return_state = STATE_HOME;
            g_app.state = STATE_LANGS;
            ui_draw_current_screen(true);
            return;
        }
        return;
    }

    // 2. Search bar
    if (y < UI_HEADER_H + UI_SEARCH_H)
    {
        ui_open_search_keyboard();
        return;
    }

    // 3. Tabs / Actions bar
    if (y < home_list_y())
    {
        int pad = 16;
        int gap = 10;
        int bw = (g_app.width - 2 * pad - 4 * gap) / 5;
        int idx = (x - pad) / (bw + gap);
        if (idx < 0 || idx > 4) return;

        if (idx == 0) // Results
        {
            if (g_app.search_results.empty() && g_app.home_tab == TAB_SEARCH)
            {
                ui_open_search_keyboard();
                return;
            }
            g_app.home_tab = TAB_SEARCH;
            g_app.home_page = 0;
            ui_draw_current_screen(true);
        }
        else if (idx == 1) // Saved
        {
            refresh_home_lists();
            g_app.home_tab = TAB_SAVED;
            g_app.home_page = 0;
            ui_draw_current_screen(true);
        }
        else if (idx == 2) // History
        {
            refresh_home_lists();
            g_app.home_tab = TAB_HISTORY;
            g_app.home_page = 0;
            ui_draw_current_screen(true);
        }
        else if (idx == 3) // Random
        {
            open_random_article();
        }
        else if (idx == 4) // Settings
        {
            g_app.return_state = STATE_HOME;
            g_app.state = STATE_SETTINGS;
            ui_draw_current_screen(true);
        }
        return;
    }

    // 4. Footer pagination
    if (y >= g_app.height - UI_FOOTER_H)
    {
        int btn_w = std::min(190, g_app.width / 4);
        if (x < btn_w + 30)
            ui_handle_prev_key();
        else if (x > g_app.width - btn_w - 30)
            ui_handle_next_key();
        return;
    }

    // 5. List rows
    int row = (y - home_list_y()) / home_row_height();
    int idx = g_app.home_page * home_rows_per_page() + row;
    if (row < 0 || idx < 0 || idx >= home_item_count())
        return;

    if (g_app.home_tab == TAB_SEARCH)
    {
        std::string title = g_app.search_results[(size_t)idx].title;
        open_article(g_app.settings.lang, title, false, false);
    }
    else if (g_app.home_tab == TAB_SAVED)
    {
        SavedArticleMeta m = g_app.saved_list[(size_t)idx];
        int rm_w = 112;
        if (x >= g_app.width - rm_w - 28)
        {
            int ans = DialogSynchro(ICON_QUESTION, "Remove saved article",
                                    ("Remove \"" + m.display_title + "\" from offline saved list?").c_str(),
                                    "Remove", "Cancel", NULL);
            if (ans == 1)
            {
                storage_delete_saved_article(m.lang, m.title);
                refresh_home_lists();
            }
            ui_draw_current_screen(true);
            return;
        }
        open_article(m.lang, m.title, false, false);
    }
    else // TAB_HISTORY
    {
        HistoryItem h = g_app.history_list[(size_t)idx];
        open_article(h.lang, h.title, false, false);
    }
}

void handle_article_tap(int x, int y)
{
    // 1. Reader Top Bar
    if (y < READER_TOP_H)
    {
        int back_w = 72;
        int fwd_w = 72;
        int home_w = 96;
        int save_w = 108;
        int right_x = g_app.width - 14 - home_w;
        int save_x = right_x - 8 - save_w;

        if (x < 14 + back_w + 4)
        {
            ui_handle_back_key();
            return;
        }
        if (x < 14 + back_w + 8 + fwd_w + 4)
        {
            if (!g_app.forward_stack.empty())
            {
                NavEntry cur = {g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page};
                g_app.back_stack.push_back(cur);
                NavEntry nxt = g_app.forward_stack.back();
                g_app.forward_stack.pop_back();
                open_article(nxt.lang, nxt.title, false, false, "", nxt.page);
            }
            return;
        }
        if (x >= right_x - 4)
        {
            if (g_app.has_article)
                storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            refresh_home_lists();
            g_app.state = STATE_HOME;
            ui_draw_current_screen(true);
            return;
        }
        if (x >= save_x - 4)
        {
            g_app.article_saved = !g_app.article_saved;
            storage_set_article_saved(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_saved);
            refresh_home_lists();
            ui_draw_current_screen(false);
            Message(ICON_INFORMATION,
                    g_app.article_saved ? "Saved offline" : "Removed from Saved",
                    g_app.article_saved ? "This article is now kept offline." : "Article unmarked from Saved list.",
                    1600);
            return;
        }
        return;
    }

    // 2. Reader Bottom Bar
    if (y >= g_app.height - READER_BOT_H)
    {
        int pad = 14;
        int gap = 8;
        int nav_btn_w = 72;
        int page_lbl_w = 136;
        int right_nav_total = nav_btn_w * 2 + page_lbl_w + gap * 2;
        int left_avail = g_app.width - 2 * pad - right_nav_total - 14;
        int tool_w = std::max(72, (left_avail - 3 * gap) / 4);

        int nx_next = g_app.width - pad - nav_btn_w;
        int nx_lbl  = nx_next - gap - page_lbl_w;
        int nx_prev = nx_lbl - gap - nav_btn_w;

        if (x >= nx_next - 4)
        {
            ui_handle_next_key();
            return;
        }
        if (x >= nx_prev - 4 && x < nx_lbl)
        {
            ui_handle_prev_key();
            return;
        }
        if (x < pad + 4 * (tool_w + gap))
        {
            int idx = (x - pad) / (tool_w + gap);
            if (idx == 0 && !g_app.parsed_article.sections.empty())
            {
                g_app.toc_page = 0;
                g_app.state = STATE_TOC;
                ui_draw_current_screen(true);
            }
            else if (idx == 1)
            {
                g_app.return_state = STATE_ARTICLE;
                g_app.state = STATE_SETTINGS;
                ui_draw_current_screen(true);
            }
            else if (idx == 2 && !g_app.sorted_langlinks.empty())
            {
                g_app.langs_for_article = true;
                g_app.langs_page = 0;
                g_app.return_state = STATE_ARTICLE;
                g_app.state = STATE_LANGS;
                ui_draw_current_screen(true);
            }
            else if (idx == 3)
            {
                ui_open_search_keyboard();
            }
        }
        return;
    }

    // 3. Reading area: first check wikilink hitboxes!
    if (g_app.has_article && g_app.article_page >= 0 &&
        g_app.article_page < (int)g_app.paginated.pages.size())
    {
        const LayoutPage &pg = g_app.paginated.pages[(size_t)g_app.article_page];
        for (size_t i = 0; i < pg.links.size(); i++)
        {
            const PageLinkHitbox &hb = pg.links[i];
            if (x >= hb.x && x <= hb.x + hb.w && y >= hb.y && y <= hb.y + hb.h)
            {
                if (!hb.target_title.empty())
                {
                    open_article(g_app.raw_article.lang, hb.target_title, true, false, hb.target_anchor);
                    return;
                }
                else if (!hb.target_anchor.empty())
                {
                    std::map<std::string, int>::const_iterator it =
                        g_app.paginated.anchor_to_page.find(hb.target_anchor);
                    if (it != g_app.paginated.anchor_to_page.end())
                    {
                        g_app.article_page = it->second;
                        ui_draw_current_screen(true);
                        return;
                    }
                }
            }
        }
    }

    // 4. Edge tap page navigation (left 28% = Prev, right 28% = Next)
    if (x < (g_app.width * 28) / 100)
        ui_handle_prev_key();
    else if (x > (g_app.width * 72) / 100)
        ui_handle_next_key();
}

void handle_toc_tap(int x, int y)
{
    if (y < UI_HEADER_H)
    {
        if (x < 160)
        {
            g_app.state = STATE_ARTICLE;
            ui_draw_current_screen(true);
        }
        return;
    }
    if (y >= g_app.height - UI_FOOTER_H)
    {
        int btn_w = std::min(190, g_app.width / 4);
        if (x < btn_w + 30) ui_handle_prev_key();
        else if (x > g_app.width - btn_w - 30) ui_handle_next_key();
        return;
    }

    int row = (y - UI_HEADER_H) / overlay_row_height();
    int idx = g_app.toc_page * overlay_rows_per_page() + row;
    int total = (int)g_app.parsed_article.sections.size() + 1;
    if (row < 0 || idx < 0 || idx >= total) return;

    if (idx == 0)
    {
        g_app.article_page = 0;
    }
    else
    {
        const WikiSection &sec = g_app.parsed_article.sections[(size_t)(idx - 1)];
        std::map<std::string, int>::const_iterator it = g_app.paginated.anchor_to_page.find(sec.anchor);
        if (it != g_app.paginated.anchor_to_page.end())
            g_app.article_page = it->second;
    }
    g_app.state = STATE_ARTICLE;
    ui_draw_current_screen(true);
}

void handle_langs_tap(int x, int y)
{
    if (y < UI_HEADER_H)
    {
        if (x < 160)
        {
            g_app.state = g_app.return_state;
            ui_draw_current_screen(true);
        }
        return;
    }
    if (y >= g_app.height - UI_FOOTER_H)
    {
        int btn_w = std::min(190, g_app.width / 4);
        if (x < btn_w + 30) ui_handle_prev_key();
        else if (x > g_app.width - btn_w - 30) ui_handle_next_key();
        return;
    }

    int row = (y - UI_HEADER_H) / overlay_row_height();
    int idx = g_app.langs_page * overlay_rows_per_page() + row;
    if (row < 0 || idx < 0) return;

    if (!g_app.langs_for_article)
    {
        if (idx < HOME_LANG_PRESET_COUNT)
        {
            g_app.settings.lang = HOME_LANG_PRESETS[idx].code;
            storage_save_settings(g_app.settings);
            g_app.state = g_app.return_state;
            ui_draw_current_screen(true);
        }
        else if (idx == HOME_LANG_PRESET_COUNT)
        {
            ui_open_custom_lang_keyboard();
        }
    }
    else
    {
        if (idx < (int)g_app.sorted_langlinks.size())
        {
            WikiLangLink ll = g_app.sorted_langlinks[(size_t)idx];
            g_app.state = STATE_ARTICLE;
            open_article(ll.lang, ll.title, true, false);
        }
    }
}

void handle_settings_tap(int x, int y)
{
    if (y < UI_HEADER_H)
    {
        if (x < 160)
        {
            g_app.state = g_app.return_state;
            ui_draw_current_screen(true);
        }
        return;
    }

    int pad = 32;
    int w = g_app.width - 2 * pad;
    int bh = 54;
    int gap = 12;
    int sec_gap = 22;
    int bw4 = (w - 3 * gap) / 4;
    int bw2 = (w - gap) / 2;
    int bw3 = (w - 2 * gap) / 3;

    int y1 = UI_HEADER_H + 22 + 38;            // Font size buttons
    int y2 = y1 + bh + sec_gap + 38;           // Typeface buttons
    int y3 = y2 + bh + sec_gap + 38;           // Images buttons
    int y4 = y3 + bh + sec_gap + 38;           // Display Mode (Color/Grayscale) buttons
    int y5 = y4 + bh + sec_gap + 38;           // Language buttons
    int y6 = y5 + bh + 28 + 18;                // Reload (if from article) or Storage

    if (y >= y1 && y <= y1 + bh && x >= pad && x <= pad + w)
    {
        int idx = (x - pad) / (bw4 + gap);
        if (idx >= 0 && idx < 4 && g_app.settings.font_size_idx != idx)
        {
            g_app.settings.font_size_idx = idx;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (y >= y2 && y <= y2 + bh && x >= pad && x <= pad + w)
    {
        bool serif = (x < pad + bw2 + gap / 2);
        if (g_app.settings.use_serif != serif)
        {
            g_app.settings.use_serif = serif;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (y >= y3 && y <= y3 + bh && x >= pad && x <= pad + w)
    {
        bool imgs = (x < pad + bw2 + gap / 2);
        if (g_app.settings.show_images != imgs)
        {
            g_app.settings.show_images = imgs;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (y >= y4 && y <= y4 + bh && x >= pad && x <= pad + w)
    {
        bool col = (x < pad + bw2 + gap / 2);
        if (g_app.settings.color_mode != col)
        {
            g_app.settings.color_mode = col;
            storage_save_settings(g_app.settings);
            image_memcache_clear();
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (y >= y5 && y <= y5 + bh && x >= pad && x <= pad + w)
    {
        int idx = (x - pad) / (bw3 + gap);
        if (idx == 0)
        {
            g_app.settings.lang = "en";
            storage_save_settings(g_app.settings);
            ui_draw_current_screen(false);
        }
        else if (idx == 1)
        {
            g_app.settings.lang = "cs";
            storage_save_settings(g_app.settings);
            ui_draw_current_screen(false);
        }
        else if (idx == 2)
        {
            g_app.langs_for_article = false;
            g_app.langs_page = 0;
            g_app.state = STATE_LANGS;
            ui_draw_current_screen(true);
        }
        return;
    }

    int storage_y = y6;
    if (g_app.return_state == STATE_ARTICLE && g_app.has_article)
    {
        if (y >= y6 && y <= y6 + bh && x >= pad && x <= pad + w)
        {
            g_app.state = STATE_ARTICLE;
            open_article(g_app.raw_article.lang, g_app.raw_article.title, false, true);
            return;
        }
        storage_y = y6 + bh + 14;
    }

    if (y >= storage_y && y <= storage_y + bh && x >= pad && x <= pad + w)
    {
        if (x < pad + bw2 + gap / 2)
        {
            int ans = DialogSynchro(ICON_QUESTION, "Clear History",
                                    "Clear all reading history entries?", "Clear", "Cancel", NULL);
            if (ans == 1)
            {
                storage_clear_history();
                refresh_home_lists();
                Message(ICON_INFORMATION, "Done", "Reading history cleared.", 1600);
            }
            ui_draw_current_screen(true);
        }
        else
        {
            int ans = DialogSynchro(ICON_QUESTION, "Clear Cache",
                                    "Clear cached articles and images? Saved articles will be kept.",
                                    "Clear", "Cancel", NULL);
            if (ans == 1)
            {
                storage_clear_unsaved_cache();
                image_memcache_clear();
                Message(ICON_INFORMATION, "Done", "Unsaved cache cleared.", 1600);
            }
            ui_draw_current_screen(true);
        }
    }
}
} // namespace

void ui_show_status_banner(const std::string &msg)
{
    int box_w = std::min(g_app.width - 80, 740);
    int box_h = 112;
    int bx = (g_app.width - box_w) / 2;
    int by = (g_app.height - box_h) / 2;

    FillArea(bx - 3, by - 3, box_w + 6, box_h + 6, BLACK);
    FillArea(bx, by, box_w, box_h, WHITE);
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(bx + 24, by, box_w - 48, box_h, msg.c_str(), ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
    PartialUpdate(bx - 3, by - 3, box_w + 6, box_h + 6);
}

void ui_draw_current_screen(bool full_refresh)
{
    switch (g_app.state)
    {
    case STATE_HOME:     draw_home_screen(); break;
    case STATE_ARTICLE:  draw_article_screen(); break;
    case STATE_TOC:      draw_toc_screen(); break;
    case STATE_LANGS:    draw_langs_screen(); break;
    case STATE_SETTINGS: draw_settings_screen(); break;
    }

    if (full_refresh)
    {
        FullUpdate();
    }
    else
    {
        SoftUpdate();
    }
}

void ui_handle_tap(int x, int y)
{
    switch (g_app.state)
    {
    case STATE_HOME:     handle_home_tap(x, y); break;
    case STATE_ARTICLE:  handle_article_tap(x, y); break;
    case STATE_TOC:      handle_toc_tap(x, y); break;
    case STATE_LANGS:    handle_langs_tap(x, y); break;
    case STATE_SETTINGS: handle_settings_tap(x, y); break;
    }
}

void ui_handle_long_press(int x, int y)
{
    // Long-press on Saved item offers to remove it
    if (g_app.state == STATE_HOME && g_app.home_tab == TAB_SAVED &&
        y >= home_list_y() && y < g_app.height - UI_FOOTER_H)
    {
        int row = (y - home_list_y()) / home_row_height();
        int idx = g_app.home_page * home_rows_per_page() + row;
        if (row >= 0 && idx >= 0 && idx < (int)g_app.saved_list.size())
        {
            SavedArticleMeta m = g_app.saved_list[(size_t)idx];
            int ans = DialogSynchro(ICON_QUESTION, "Remove saved article",
                                    ("Remove \"" + m.display_title + "\" from offline saved list?").c_str(),
                                    "Remove", "Cancel", NULL);
            if (ans == 1)
            {
                storage_delete_saved_article(m.lang, m.title);
                refresh_home_lists();
            }
            ui_draw_current_screen(true);
        }
    }
    (void)x;
}

void ui_handle_prev_key()
{
    if (g_app.state == STATE_ARTICLE)
    {
        if (g_app.article_page > 0)
        {
            g_app.article_page--;
            storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            g_app.partial_flip_count++;
            bool full = (g_app.partial_flip_count % 6 == 0);
            ui_draw_current_screen(full);
        }
    }
    else if (g_app.state == STATE_HOME)
    {
        if (g_app.home_page > 0)
        {
            g_app.home_page--;
            ui_draw_current_screen(true);
        }
    }
    else if (g_app.state == STATE_TOC)
    {
        if (g_app.toc_page > 0)
        {
            g_app.toc_page--;
            ui_draw_current_screen(true);
        }
    }
    else if (g_app.state == STATE_LANGS)
    {
        if (g_app.langs_page > 0)
        {
            g_app.langs_page--;
            ui_draw_current_screen(true);
        }
    }
}

void ui_handle_next_key()
{
    if (g_app.state == STATE_ARTICLE)
    {
        if (g_app.article_page + 1 < (int)g_app.paginated.pages.size())
        {
            g_app.article_page++;
            storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            g_app.partial_flip_count++;
            bool full = (g_app.partial_flip_count % 6 == 0);
            ui_draw_current_screen(full);
        }
    }
    else if (g_app.state == STATE_HOME)
    {
        if (g_app.home_page + 1 < home_total_pages())
        {
            g_app.home_page++;
            ui_draw_current_screen(true);
        }
    }
    else if (g_app.state == STATE_TOC)
    {
        int total = (int)g_app.parsed_article.sections.size() + 1;
        int tp = std::max(1, (total + overlay_rows_per_page() - 1) / overlay_rows_per_page());
        if (g_app.toc_page + 1 < tp)
        {
            g_app.toc_page++;
            ui_draw_current_screen(true);
        }
    }
    else if (g_app.state == STATE_LANGS)
    {
        int total = g_app.langs_for_article ? (int)g_app.sorted_langlinks.size() : (HOME_LANG_PRESET_COUNT + 1);
        int tp = std::max(1, (total + overlay_rows_per_page() - 1) / overlay_rows_per_page());
        if (g_app.langs_page + 1 < tp)
        {
            g_app.langs_page++;
            ui_draw_current_screen(true);
        }
    }
}

void ui_handle_back_key()
{
    if (g_app.state == STATE_TOC)
    {
        g_app.state = STATE_ARTICLE;
        ui_draw_current_screen(true);
        return;
    }
    if (g_app.state == STATE_LANGS || g_app.state == STATE_SETTINGS)
    {
        g_app.state = g_app.return_state;
        ui_draw_current_screen(true);
        return;
    }
    if (g_app.state == STATE_ARTICLE)
    {
        if (!g_app.back_stack.empty())
        {
            NavEntry cur = {g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page};
            g_app.forward_stack.push_back(cur);
            NavEntry prev = g_app.back_stack.back();
            g_app.back_stack.pop_back();
            open_article(prev.lang, prev.title, false, false, "", prev.page);
        }
        else
        {
            if (g_app.has_article)
                storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            refresh_home_lists();
            g_app.state = STATE_HOME;
            ui_draw_current_screen(true);
        }
        return;
    }
    // Home: close app
    CloseApp();
}

void ui_open_search_keyboard()
{
    snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%s", g_app.last_search_query.c_str());
    std::string prompt = "Search Wikipedia (" + to_upper_ascii(g_app.settings.lang) + ")";
    OpenKeyboard(prompt.c_str(), g_app.kbd_buf, (int)sizeof(g_app.kbd_buf) - 1, KBD_NORMAL, on_search_keyboard_done);
}

void ui_open_custom_lang_keyboard()
{
    snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%s", g_app.settings.lang.c_str());
    OpenKeyboard("Wikipedia language code (e.g. en, cs, de)", g_app.kbd_buf, 16, KBD_NORMAL, on_custom_lang_keyboard_done);
}
