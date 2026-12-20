#include "ui.h"
#include "app.h"
#include "i18n.h"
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
                     : (g_app.settings.color_mode ? 0x000050CC : BLACK);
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

inline int S(int px) { return g_app.ui.sc(px); }

#ifdef WIKI_SIMULATOR
struct StatusSnapshot
{
    int hour;
    int minute;
    int battery;
    bool charging;
    bool wifi_on;
    std::string wifi_name;

    bool operator!=(const StatusSnapshot &o) const
    {
        return hour != o.hour || minute != o.minute || battery != o.battery ||
               charging != o.charging || wifi_on != o.wifi_on || wifi_name != o.wifi_name;
    }
};

StatusSnapshot g_last_status = {-1, -1, -1, false, false, ""};

StatusSnapshot read_status_snapshot()
{
    StatusSnapshot st;
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    st.hour = tmv.tm_hour;
    st.minute = tmv.tm_min;

    int bat = GetBatteryPower();
    if (bat < 0) bat = 0;
    if (bat > 100) bat = 100;
    st.battery = bat;
    st.charging = (IsCharging() != 0);

    iv_netinfo *ni = NetInfo();
    st.wifi_on = (ni && ni->connected != 0);
    if (st.wifi_on && ni->name[0])
        st.wifi_name = ni->name;
    return st;
}
#endif

void draw_status_bar()
{
    if (!g_app.settings.show_status_bar) return;

#ifndef WIKI_SIMULATOR
    // Use PocketBook's real native system status bar
    DrawPanel(NULL, "", "", -1);
    return;
#else
    int sh = g_app.ui.status_h;
    if (sh <= 0) return;

    StatusSnapshot st = read_status_snapshot();
    g_last_status = st;

    bool col = g_app.settings.color_mode;
    int bg = col ? 0x00F3F6FA : 0x00F4F4F4;
    int sep = col ? 0x00C0CEDC : 0x00CCCCCC;
    FillArea(0, 0, g_app.width, sh, bg);
    FillArea(0, sh - 1, g_app.width, 1, sep);

    // 1. Left: Wi-Fi signal bars + status
    int pad_x = S(18);
    int bar_w = std::max(2, S(3));
    int bar_gap = std::max(2, S(2));
    int bar_base_y = sh - S(8);
    int wifi_col = st.wifi_on ? (col ? 0x001B6B4A : BLACK) : 0x00999999;
    for (int i = 0; i < 4; i++)
    {
        int bh = S(4 + i * 3);
        int bx = pad_x + i * (bar_w + bar_gap);
        FillArea(bx, bar_base_y - bh, bar_w, bh, st.wifi_on ? wifi_col : 0x00BBBBBB);
    }
    if (!st.wifi_on)
    {
        // Subtle diagonal slash across offline bars
        int x0 = pad_x;
        int x1 = pad_x + 4 * (bar_w + bar_gap);
        DrawLine(x0, bar_base_y - S(14), x1, bar_base_y, 0x00777777);
    }

    int wifi_txt_x = pad_x + 4 * (bar_w + bar_gap) + S(8);
    std::string wifi_lbl = st.wifi_on
                               ? (st.wifi_name.empty() ? "Wi-Fi" : ("Wi-Fi: " + st.wifi_name))
                               : "Offline";
    SetFont(g_app.font_small, st.wifi_on ? (col ? 0x001D4E89 : BLACK) : 0x00666666);
    DrawTextRect(wifi_txt_x, 0, g_app.width / 3 - wifi_txt_x, sh - 1, wifi_lbl.c_str(),
                 ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    // 2. Center: Clock HH:MM
    char clk[16];
    snprintf(clk, sizeof(clk), "%02d:%02d", st.hour, st.minute);
    SetFont(g_app.font_small, BLACK);
    DrawTextRect(g_app.width / 3, 0, g_app.width / 3, sh - 1, clk, ALIGN_CENTER | VALIGN_MIDDLE);

    // 3. Right: Battery percentage + crisp vector battery icon
    int bat_w = S(30);
    int bat_h = S(15);
    int cap_w = std::max(2, S(3));
    int cap_h = std::max(4, S(7));
    int bat_x = g_app.width - pad_x - bat_w - cap_w;
    int bat_y = (sh - bat_h) / 2;

    int bat_col = BLACK;
    if (col)
    {
        if (st.charging) bat_col = 0x001B6B4A;
        else if (st.battery <= 15) bat_col = 0x00B82626;
        else bat_col = 0x00223344;
    }

    DrawRect(bat_x, bat_y, bat_w, bat_h, bat_col);
    FillArea(bat_x + bat_w, bat_y + (bat_h - cap_h) / 2, cap_w, cap_h, bat_col);

    int inner_w = bat_w - 4;
    int inner_h = bat_h - 4;
    int fill_w = (inner_w * st.battery) / 100;
    if (fill_w > 0 && inner_h > 0)
        FillArea(bat_x + 2, bat_y + 2, fill_w, inner_h, bat_col);

    char bbuf[24];
    snprintf(bbuf, sizeof(bbuf), st.charging ? "+%d%%" : "%d%%", st.battery);
    SetFont(g_app.font_small, bat_col);
    DrawTextRect(g_app.width * 2 / 3, 0, bat_x - S(8) - g_app.width * 2 / 3, sh - 1,
                 bbuf, ALIGN_RIGHT | VALIGN_MIDDLE);
#endif
}

void draw_footer_pagination(int cur_page, int total_pages, const char *extra_left = NULL)
{
    int fh = g_app.ui.footer_h;
    int y = g_app.height - fh;
    FillArea(0, y, g_app.width, fh, WHITE);
    FillArea(0, y, g_app.width, 2, BLACK);

    int btn_w = std::min(S(190), g_app.width / 4);
    int pad = S(20);
    int vpad = S(10);
    int btn_h = fh - 2 * vpad;
    int by = y + vpad;

    if (total_pages < 1) total_pages = 1;
    draw_button(pad, by, btn_w, btn_h, tr("< Prev"), false, cur_page <= 0);
    draw_button(g_app.width - btn_w - pad, by, btn_w, btn_h, tr("Next >"), false, cur_page >= total_pages - 1);

    char buf[96];
    if (extra_left && extra_left[0])
        snprintf(buf, sizeof(buf), tr("%s  |  Page %d / %d"), extra_left, cur_page + 1, total_pages);
    else
        snprintf(buf, sizeof(buf), tr("Page %d / %d"), cur_page + 1, total_pages);

    SetFont(g_app.font_regular, BLACK);
    DrawTextRect(btn_w + pad + S(10), y, g_app.width - 2 * (btn_w + pad + S(10)), fh,
                 buf, ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
}

int home_tabs_bottom()
{
    return g_app.ui.header_bottom() + g_app.ui.search_h + g_app.ui.tabs_h;
}

int home_search_banner_row_h()
{
    return S(64);
}

int home_search_banners_h()
{
    if (g_app.home_tab != TAB_SEARCH) return 0;
    int cnt = 0;
    if (!g_app.search_suggestion.empty()) cnt++;
    if (!g_app.search_exact_title.empty()) cnt++;
    return cnt * home_search_banner_row_h();
}

bool home_has_discovery_feed()
{
    return g_app.settings.show_discovery && g_app.discovery_loaded &&
           (g_app.discovery_feed.has_featured || !g_app.discovery_feed.on_this_day.empty());
}

bool home_shows_full_discovery()
{
    return g_app.home_tab == TAB_SEARCH &&
           g_app.search_results.empty() &&
           g_app.search_suggestion.empty() &&
           g_app.search_exact_title.empty() &&
           g_app.settings.show_discovery;
}

bool home_shows_saved_featured_strip()
{
    return g_app.home_tab == TAB_SAVED &&
           g_app.home_page == 0 &&
           g_app.settings.show_discovery &&
           g_app.discovery_loaded &&
           g_app.discovery_feed.has_featured;
}

int home_saved_banner_h()
{
    return home_shows_saved_featured_strip() ? S(84) : 0;
}

int home_list_y()
{
    return home_tabs_bottom() + home_search_banners_h() + home_saved_banner_h();
}

struct HomeDiscoveryLayout
{
    int x, w;
    int hdr_y, hdr_h;
    int ref_x, ref_y, ref_w, ref_h;
    bool has_feat;
    int feat_y, feat_h;
    int feat_btn_x, feat_btn_y, feat_btn_w, feat_btn_h;
    int otd_hdr_y, otd_hdr_h;
    int otd_y, otd_row_h, otd_count;
    int load_x, load_y, load_w, load_h;
};

HomeDiscoveryLayout compute_home_discovery_layout()
{
    HomeDiscoveryLayout d;
    memset(&d, 0, sizeof(d));
    int pad = S(20);
    d.x = pad;
    d.w = g_app.width - 2 * pad;

    int top = home_tabs_bottom() + S(10);
    int bot = g_app.height - g_app.ui.footer_h - S(10);
    int avail = std::max(S(160), bot - top);

    if (!home_has_discovery_feed())
    {
        d.load_w = std::min(S(320), d.w - S(40));
        d.load_h = S(54);
        d.load_x = (g_app.width - d.load_w) / 2;
        d.load_y = top + S(190);
        return d;
    }

    d.hdr_y = top;
    d.hdr_h = S(46);
    d.ref_w = S(124);
    d.ref_h = S(38);
    d.ref_x = d.x + d.w - d.ref_w;
    d.ref_y = d.hdr_y + (d.hdr_h - d.ref_h) / 2;

    int cur_y = d.hdr_y + d.hdr_h + S(8);
    d.has_feat = g_app.discovery_feed.has_featured;
    if (d.has_feat)
    {
        bool has_otd = !g_app.discovery_feed.on_this_day.empty();
        int max_feat_h = has_otd ? std::min(S(248), (avail * 38) / 100) : std::min(S(360), avail - S(60));
        d.feat_y = cur_y;
        d.feat_h = std::max(S(150), max_feat_h);
        d.feat_btn_w = S(112);
        d.feat_btn_h = S(42);
        d.feat_btn_x = d.x + d.w - S(16) - d.feat_btn_w;
        d.feat_btn_y = d.feat_y + S(12);
        cur_y = d.feat_y + d.feat_h + S(14);
    }

    if (!g_app.discovery_feed.on_this_day.empty() && cur_y + S(100) < bot)
    {
        d.otd_hdr_y = cur_y;
        d.otd_hdr_h = S(38);
        d.otd_y = d.otd_hdr_y + d.otd_hdr_h;
        int rem = bot - d.otd_y;
        int max_items = (int)g_app.discovery_feed.on_this_day.size();
        int min_row = S(84);
        int fit = std::max(1, rem / min_row);
        d.otd_count = std::min(max_items, fit);
        d.otd_row_h = std::min(S(136), rem / std::max(1, d.otd_count));
    }
    return d;
}

int home_row_height()
{
    return (g_app.home_tab == TAB_SEARCH) ? S(114) : S(90);
}

int home_rows_per_page()
{
    int avail = g_app.height - home_list_y() - g_app.ui.footer_h;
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

int overlay_row_height() { return S(74); }

int overlay_rows_per_page()
{
    int avail = g_app.height - g_app.ui.header_bottom() - g_app.ui.footer_h;
    int r = avail / overlay_row_height();
    return r > 0 ? r : 1;
}

// ============================================================================
// Screen Renderers
// ============================================================================
struct HomeSearchBarLayout
{
    int sy, sh;
    int input_x, input_y, input_w, input_h;
    bool has_clear;
    int clr_x, clr_w;
    int sbtn_x, sbtn_w;
};

HomeSearchBarLayout compute_home_search_bar_layout()
{
    HomeSearchBarLayout b;
    b.sy = g_app.ui.header_bottom();
    b.sh = g_app.ui.search_h;
    int pad = S(20);
    int gap = S(10);
    b.input_x = pad;
    b.input_y = b.sy + S(12);
    b.input_h = b.sh - 2 * S(12);
    b.sbtn_w = S(148);
    b.sbtn_x = g_app.width - pad - b.sbtn_w;

    b.has_clear = !g_app.last_search_query.empty() ||
                  !g_app.search_results.empty() ||
                  !g_app.search_suggestion.empty() ||
                  !g_app.search_exact_title.empty();
    if (b.has_clear)
    {
        b.clr_w = S(64);
        b.clr_x = b.sbtn_x - gap - b.clr_w;
        b.input_w = std::max(S(100), b.clr_x - gap - b.input_x);
    }
    else
    {
        b.clr_w = 0;
        b.clr_x = 0;
        b.input_w = std::max(S(100), b.sbtn_x - gap - b.input_x);
    }
    return b;
}

void clear_home_search()
{
    g_app.last_search_query.clear();
    g_app.search_results.clear();
    g_app.search_suggestion.clear();
    g_app.search_exact_title.clear();
    g_app.home_page = 0;
}

void draw_home_screen()
{
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int sh = g_app.ui.search_h;
    int th = g_app.ui.tabs_h;

    // 1. Header bar
    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);

    int exit_w = S(108);
    int lang_w = S(136);
    int btn_h = g_app.ui.hdr_btn_h;
    int by = top_y + (hh - btn_h) / 2;
    int pad_r = S(20);
    int gap_h = S(16);

    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(24), top_y, g_app.width - exit_w - lang_w - pad_r - gap_h - S(40), hh,
                 "WikiReader", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    std::string lang_lbl = std::string(tr("Lang: ")) + to_upper_ascii(g_app.settings.lang);
    draw_button(g_app.width - exit_w - lang_w - pad_r - gap_h, by, lang_w, btn_h, lang_lbl.c_str(), false);
    draw_button(g_app.width - exit_w - pad_r, by, exit_w, btn_h, tr("Exit"), false);

    // 2. Search bar (with 1-tap Clear button when a query/results are present)
    HomeSearchBarLayout sb = compute_home_search_bar_layout();
    int sy = sb.sy;

    FillArea(sb.input_x, sb.input_y, sb.input_w, sb.input_h, 0x00F6F6F6);
    DrawRect(sb.input_x, sb.input_y, sb.input_w, sb.input_h, BLACK);
    DrawRect(sb.input_x + 1, sb.input_y + 1, sb.input_w - 2, sb.input_h - 2, BLACK);

    if (g_app.last_search_query.empty())
    {
        SetFont(g_app.font_regular, 0x00666666);
        DrawTextRect(sb.input_x + S(16), sb.input_y, sb.input_w - S(32), sb.input_h,
                     tr("Tap to search Wikipedia..."), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    else
    {
        SetFont(g_app.font_regular, BLACK);
        DrawTextRect(sb.input_x + S(16), sb.input_y, sb.input_w - S(32), sb.input_h,
                     g_app.last_search_query.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }

    if (sb.has_clear)
        draw_button(sb.clr_x, sb.input_y, sb.clr_w, sb.input_h, "×", false);

    draw_button(sb.sbtn_x, sb.input_y, sb.sbtn_w, sb.input_h, tr("Search"), true);

    // 3. Tabs / Actions bar (5 buttons: Results | Saved | History | Random | Settings)
    int ty = sy + sh;
    FillArea(0, ty, g_app.width, th, WHITE);
    FillArea(0, ty + th - 2, g_app.width, 2, 0x00888888);

    int pad = S(16);
    int gap = S(10);
    int bw = (g_app.width - 2 * pad - 4 * gap) / 5;
    int bh = th - S(14);
    int tby = ty + S(6);

    char saved_lbl[48];
    snprintf(saved_lbl, sizeof(saved_lbl), tr("Saved (%d)"), (int)g_app.saved_list.size());

    draw_button(pad + 0 * (bw + gap), tby, bw, bh, tr("Results"), g_app.home_tab == TAB_SEARCH);
    draw_button(pad + 1 * (bw + gap), tby, bw, bh, saved_lbl, g_app.home_tab == TAB_SAVED);
    draw_button(pad + 2 * (bw + gap), tby, bw, bh, tr("History"), g_app.home_tab == TAB_HISTORY);
    draw_button(pad + 3 * (bw + gap), tby, bw, bh, tr("Random"), false);
    draw_button(pad + 4 * (bw + gap), tby, bw, bh, tr("Settings"), false);

    // 3b. Search suggestions ("Did you mean...") & exact-title direct shortcut banners
    if (g_app.home_tab == TAB_SEARCH)
    {
        int by_cur = home_tabs_bottom();
        int brh = home_search_banner_row_h();
        bool col = g_app.settings.color_mode;
        int pill_w = S(124);
        int pill_h = S(42);
        int pad_b = S(20);

        if (!g_app.search_suggestion.empty())
        {
            int bg = col ? 0x00EEF5FD : 0x00F3F3F3;
            int fg = col ? 0x001D4E89 : BLACK;
            FillArea(0, by_cur, g_app.width, brh, bg);
            FillArea(0, by_cur + brh - 1, g_app.width, 1, col ? 0x00B8CBE0 : 0x00BBBBBB);
            FillArea(0, by_cur, S(5), brh, fg);

            std::string txt = std::string(tr("Did you mean:  ")) + g_app.search_suggestion;
            SetFont(g_app.font_bold, fg);
            DrawTextRect(pad_b, by_cur, g_app.width - 2 * pad_b - pill_w - S(12), brh,
                         txt.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            draw_button(g_app.width - pad_b - pill_w, by_cur + (brh - pill_h) / 2,
                        pill_w, pill_h, tr("Search"), false);
            by_cur += brh;
        }

        if (!g_app.search_exact_title.empty())
        {
            int bg = col ? 0x00EBF6EE : 0x00EFEFEF;
            int fg = col ? 0x00155724 : BLACK;
            FillArea(0, by_cur, g_app.width, brh, bg);
            FillArea(0, by_cur + brh - 1, g_app.width, 1, col ? 0x00B2D4BC : 0x00BBBBBB);
            FillArea(0, by_cur, S(5), brh, fg);

            std::string txt = std::string(tr("Exact match:  ")) + g_app.search_exact_title;
            SetFont(g_app.font_bold, fg);
            DrawTextRect(pad_b, by_cur, g_app.width - 2 * pad_b - pill_w - S(12), brh,
                         txt.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            draw_button(g_app.width - pad_b - pill_w, by_cur + (brh - pill_h) / 2,
                        pill_w, pill_h, tr("Open"), true);
            by_cur += brh;
        }
    }

    // 3c. Compact Featured Article banner at top of Saved tab (page 0) when discovery is enabled
    if (home_shows_saved_featured_strip())
    {
        int by_cur = home_tabs_bottom();
        int bh_strip = home_saved_banner_h();
        bool col = g_app.settings.color_mode;
        int bg = col ? 0x00EEF5FD : 0x00F4F4F4;
        int accent = col ? 0x000050CC : BLACK;
        int sep = col ? 0x00B8CBE0 : 0x00BBBBBB;

        FillArea(0, by_cur, g_app.width, bh_strip, bg);
        FillArea(0, by_cur + bh_strip - 1, g_app.width, 1, sep);
        FillArea(0, by_cur, S(6), bh_strip, accent);

        int pad_b = S(18);
        int more_w = S(92);
        int read_w = S(96);
        int btn_h_s = S(44);
        int btn_y_s = by_cur + (bh_strip - btn_h_s) / 2;
        int more_x = g_app.width - pad_b - more_w;
        int read_x = more_x - S(8) - read_w;

        int badge_w = S(112);
        int badge_h = S(28);
        const char *blbl = (g_app.discovery_feed.featured.label == "Featured Article")
                               ? tr("FEATURED")
                               : tr("POPULAR");
        draw_badge(pad_b, by_cur + S(12), badge_w, badge_h, blbl);

        int tx = pad_b + badge_w + S(12);
        int tw = std::max(S(80), read_x - tx - S(12));
        SetFont(g_app.font_bold, accent);
        DrawTextRect(tx, by_cur + S(8), tw, S(34),
                     g_app.discovery_feed.featured.display_title.c_str(),
                     ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        SetFont(g_app.font_small, 0x00444444);
        DrawTextRect(pad_b, by_cur + S(44), read_x - pad_b - S(12), S(32),
                     g_app.discovery_feed.featured.extract.c_str(),
                     ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        draw_button(read_x, btn_y_s, read_w, btn_h_s, tr("Read"), true);
        draw_button(more_x, btn_y_s, more_w, btn_h_s, tr("More"), false);
    }

    // 4. List content (or full Discovery Feed on empty Search tab)
    int list_y = home_list_y();
    int rh = home_row_height();
    int rpp = home_rows_per_page();
    int total_items = home_item_count();
    int total_pages = home_total_pages();
    if (g_app.home_page >= total_pages) g_app.home_page = total_pages - 1;
    if (g_app.home_page < 0) g_app.home_page = 0;

    if (home_shows_full_discovery())
    {
        HomeDiscoveryLayout d = compute_home_discovery_layout();
        bool col = g_app.settings.color_mode;
        int accent = col ? 0x000050CC : BLACK;

        if (!home_has_discovery_feed())
        {
            const char *empty_msg = tr("Tap the search bar above to look up any Wikipedia topic,\nor tap Random to explore an article.");
            SetFont(g_app.font_regular, 0x00555555);
            DrawTextRect(S(48), list_y + S(56), g_app.width - S(96), S(120),
                         empty_msg, ALIGN_CENTER | VALIGN_TOP);
            draw_button(d.load_x, d.load_y, d.load_w, d.load_h, tr("Load Today's Feed"), false);
        }
        else
        {
            // Header strip: Today on Wikipedia + Refresh
            std::string htxt = std::string(tr("Today on Wikipedia")) + " (" +
                               to_upper_ascii(g_app.discovery_feed.lang) + ")  •  " +
                               g_app.discovery_feed.date_key;
            SetFont(g_app.font_bold, accent);
            DrawTextRect(d.x, d.hdr_y, d.ref_x - d.x - S(12), d.hdr_h,
                         htxt.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            draw_button(d.ref_x, d.ref_y, d.ref_w, d.ref_h, tr("Refresh"), false);

            // Featured Article / Popular Today card
            if (d.has_feat)
            {
                int card_bg = col ? 0x00F4F8FD : 0x00F6F6F6;
                int card_bd = col ? 0x0099B8DB : 0x00888888;
                FillArea(d.x, d.feat_y, d.w, d.feat_h, card_bg);
                DrawRect(d.x, d.feat_y, d.w, d.feat_h, card_bd);
                FillArea(d.x, d.feat_y, S(6), d.feat_h, accent);

                int pad_c = S(18);
                int badge_w = S(196);
                int badge_h = S(28);
                draw_badge(d.x + pad_c, d.feat_y + S(12), badge_w, badge_h,
                           tr(g_app.discovery_feed.featured.label.c_str()));
                draw_button(d.feat_btn_x, d.feat_btn_y, d.feat_btn_w, d.feat_btn_h, tr("Read"), true);

                int title_y = d.feat_y + S(48);
                SetFont(g_app.font_title, BLACK);
                DrawTextRect(d.x + pad_c, title_y, d.feat_btn_x - d.x - pad_c - S(12), S(38),
                             g_app.discovery_feed.featured.display_title.c_str(),
                             ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                int ext_y = title_y + S(42);
                int ext_h = std::max(S(36), (d.feat_y + d.feat_h) - ext_y - S(12));
                SetFont(g_app.font_regular, 0x00222222);
                DrawTextRect(d.x + pad_c, ext_y, d.w - 2 * pad_c, ext_h,
                             g_app.discovery_feed.featured.extract.c_str(),
                             ALIGN_LEFT | VALIGN_TOP | DOTS);
            }

            // On This Day / In the News / Trending card
            if (d.otd_count > 0)
            {
                std::string sec_lbl = g_app.discovery_feed.secondary_label.empty()
                                          ? tr("On This Day")
                                          : tr(g_app.discovery_feed.secondary_label.c_str());
                SetFont(g_app.font_bold, accent);
                DrawTextRect(d.x, d.otd_hdr_y, d.w, d.otd_hdr_h,
                             sec_lbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
                FillArea(d.x, d.otd_hdr_y + d.otd_hdr_h - 2, d.w, 2, col ? 0x00A8C4E0 : 0x00888888);

                for (int i = 0; i < d.otd_count; i++)
                {
                    const WikiOnThisDayItem &it = g_app.discovery_feed.on_this_day[(size_t)i];
                    int ry = d.otd_y + i * d.otd_row_h;
                    FillArea(d.x, ry + d.otd_row_h - 1, d.w, 1, 0x00CCCCCC);

                    int tx = d.x + S(8);
                    int open_w = S(92);
                    int open_h = S(40);
                    int open_x = d.x + d.w - open_w - S(6);
                    int open_y = ry + (d.otd_row_h - open_h) / 2;

                    if (it.year > 0)
                    {
                        char ybuf[16];
                        snprintf(ybuf, sizeof(ybuf), "%d", it.year);
                        int ybw = S(78);
                        draw_badge(tx, ry + S(12), ybw, S(30), ybuf);
                        tx += ybw + S(12);
                    }

                    int tw = std::max(S(100), open_x - tx - S(12));
                    SetFont(g_app.font_bold, BLACK);
                    DrawTextRect(tx, ry + S(8), tw, S(32),
                                 it.article_display_title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                    SetFont(g_app.font_small, 0x00333333);
                    DrawTextRect(tx, ry + S(40), tw, std::max(S(32), d.otd_row_h - S(46)),
                                 it.text.c_str(), ALIGN_LEFT | VALIGN_TOP | DOTS);

                    draw_button(open_x, open_y, open_w, open_h, tr("Open"), false);
                }
            }
        }
    }
    else if (total_items == 0)
    {
        const char *empty_msg = "";
        if (g_app.home_tab == TAB_SEARCH)
        {
            if (!g_app.search_suggestion.empty() || !g_app.search_exact_title.empty())
                empty_msg = tr("No additional full-text matches.\nTap the suggestion above.");
            else
                empty_msg = tr("Tap the search bar above to look up any Wikipedia topic,\nor tap Random to explore an article.");
        }
        else if (g_app.home_tab == TAB_SAVED)
            empty_msg = tr("No saved offline articles yet.\nOpen any article and tap Save to keep it offline.");
        else
            empty_msg = tr("Your reading history is empty.");

        SetFont(g_app.font_regular, 0x00555555);
        DrawTextRect(S(48), list_y + S(80), g_app.width - S(96), S(200), empty_msg, ALIGN_CENTER | VALIGN_TOP);
    }
    else
    {
        int start = g_app.home_page * rpp;
        int end = std::min(total_items, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            int row = idx - start;
            int ry = list_y + row * rh;

            FillArea(S(20), ry + rh - 1, g_app.width - S(40), 1, 0x00CCCCCC);

            if (g_app.home_tab == TAB_SEARCH)
            {
                const WikiSearchResult &sr = g_app.search_results[(size_t)idx];
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(S(28), ry + S(10), g_app.width - S(56), S(32), sr.title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                SetFont(g_app.font_small, 0x00444444);
                DrawTextRect(S(28), ry + S(46), g_app.width - S(56), rh - S(54),
                             sr.snippet.empty() ? tr("(No preview snippet)") : sr.snippet.c_str(),
                             ALIGN_LEFT | VALIGN_TOP | DOTS);
            }
            else if (g_app.home_tab == TAB_SAVED)
            {
                const SavedArticleMeta &m = g_app.saved_list[(size_t)idx];
                int rm_w = S(112);
                int rm_h = S(46);
                int badge_w = S(56);
                std::string lcode = to_upper_ascii(m.lang);

                draw_badge(S(24), ry + S(14), badge_w, S(30), lcode.c_str());

                int text_x = S(24) + badge_w + S(14);
                int text_w = g_app.width - text_x - rm_w - S(36);
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(text_x, ry + S(10), text_w, S(36),
                             m.display_title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                char meta[128];
                snprintf(meta, sizeof(meta), tr("Offline  |  Page %d  |  %s"),
                         m.last_page + 1, format_timestamp(m.updated_at).c_str());
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(text_x, ry + S(48), text_w, S(30),
                             meta, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                draw_button(g_app.width - rm_w - S(24), ry + (rh - rm_h) / 2, rm_w, rm_h, tr("Remove"), false);
            }
            else // TAB_HISTORY
            {
                const HistoryItem &h = g_app.history_list[(size_t)idx];
                int badge_w = S(56);
                std::string lcode = to_upper_ascii(h.lang);

                draw_badge(S(24), ry + S(14), badge_w, S(30), lcode.c_str());

                int text_x = S(24) + badge_w + S(14);
                int text_w = g_app.width - text_x - S(28);
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(text_x, ry + S(10), text_w, S(36),
                             h.display_title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

                std::string ts = format_timestamp(h.visited_at);
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(text_x, ry + S(48), text_w, S(30),
                             ts.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            }
        }
    }

    // 5. Footer pagination
    const char *tab_label = (g_app.home_tab == TAB_SEARCH) ? "Results" :
                            (g_app.home_tab == TAB_SAVED ? "Saved Offline" : "History");
    draw_footer_pagination(g_app.home_page, total_pages, tab_label);
}

struct CitationPopupLayout
{
    int x, y, w, h;
    int hdr_h;
    int close_x, close_y, close_w, close_h;
    int body_x, body_y, body_w, body_h;
    bool has_link;
    bool has_jump;
    int link_x, link_y, link_w, link_h;
    int jump_x, jump_y, jump_w, jump_h;
    ArticleCitation cit;

    CitationPopupLayout()
        : x(0), y(0), w(0), h(0), hdr_h(0),
          close_x(0), close_y(0), close_w(0), close_h(0),
          body_x(0), body_y(0), body_w(0), body_h(0),
          has_link(false), has_jump(false),
          link_x(0), link_y(0), link_w(0), link_h(0),
          jump_x(0), jump_y(0), jump_w(0), jump_h(0) {}
};

CitationPopupLayout compute_citation_popup_layout()
{
    CitationPopupLayout p;

    std::map<std::string, ArticleCitation>::const_iterator it =
        g_app.parsed_article.citations.find(g_app.citation_popup_id);
    if (it != g_app.parsed_article.citations.end())
    {
        p.cit = it->second;
    }
    else
    {
        p.cit.id = g_app.citation_popup_id;
        p.cit.text = "Footnote text is not available for this citation.";
    }

    p.has_link = !p.cit.link_title.empty();
    p.has_jump = (g_app.settings.ref_mode >= 2 &&
                  g_app.paginated.anchor_to_page.count(p.cit.id) != 0);

    int pad_x = S(26);
    p.w = std::min(g_app.width - 2 * pad_x, S(960));
    p.x = (g_app.width - p.w) / 2;
    p.hdr_h = S(56);

    int inner_pad = S(20);
    p.body_w = p.w - 2 * inner_pad;

    // Estimate wrapped line count for crisp auto-sizing
    SetFont(g_app.font_regular, BLACK);
    int avg_cw = std::max(S(10), StringWidth("abcdef") / 6);
    int chars_per_line = std::max(24, p.body_w / avg_cw);
    int est_lines = std::max(2, (int)((p.cit.text.size() + (size_t)chars_per_line - 1) / (size_t)chars_per_line) + 1);
    int line_h = S(32);
    int max_body_h = std::max(S(130), (g_app.height * 38) / 100);
    p.body_h = std::min(max_body_h, std::max(S(92), est_lines * line_h));

    int act_btn_h = S(48);
    int act_area_h = (p.has_link || p.has_jump) ? (act_btn_h + S(16)) : 0;

    p.h = p.hdr_h + S(16) + p.body_h + S(16) + act_area_h;
    int max_total_h = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - S(32);
    if (p.h > max_total_h)
    {
        p.body_h = std::max(S(80), p.body_h - (p.h - max_total_h));
        p.h = max_total_h;
    }

    p.y = g_app.height - g_app.ui.reader_bot_h - S(16) - p.h;
    p.close_w = S(104);
    p.close_h = S(40);
    p.close_x = p.x + p.w - S(12) - p.close_w;
    p.close_y = p.y + (p.hdr_h - p.close_h) / 2;

    p.body_x = p.x + inner_pad;
    p.body_y = p.y + p.hdr_h + S(14);

    if (p.has_link || p.has_jump)
    {
        int ay = p.y + p.h - act_btn_h - S(14);
        int gap = S(12);
        if (p.has_link && p.has_jump)
        {
            int bw = (p.body_w - gap) / 2;
            p.link_x = p.body_x; p.link_y = ay; p.link_w = bw; p.link_h = act_btn_h;
            p.jump_x = p.body_x + bw + gap; p.jump_y = ay; p.jump_w = bw; p.jump_h = act_btn_h;
        }
        else if (p.has_link)
        {
            p.link_x = p.body_x; p.link_y = ay; p.link_w = p.body_w; p.link_h = act_btn_h;
        }
        else
        {
            p.jump_x = p.body_x; p.jump_y = ay; p.jump_w = p.body_w; p.jump_h = act_btn_h;
        }
    }
    return p;
}

void draw_citation_popup()
{
    CitationPopupLayout p = compute_citation_popup_layout();
    bool col = g_app.settings.color_mode;
    int accent = col ? 0x001D4E89 : BLACK;
    int hdr_bg = col ? 0x00EBF2FA : 0x00EFEFEF;

    // Subtle drop border + clean white card
    FillArea(p.x - 3, p.y - 3, p.w + 6, p.h + 6, accent);
    FillArea(p.x, p.y, p.w, p.h, WHITE);

    // Header strip
    FillArea(p.x, p.y, p.w, p.hdr_h, hdr_bg);
    FillArea(p.x, p.y + p.hdr_h - 1, p.w, 1, col ? 0x00B8CBE0 : 0x00AAAAAA);

    std::string title = tr("Reference");
    if (!g_app.citation_popup_label.empty())
        title += " " + g_app.citation_popup_label;
    SetFont(g_app.font_bold, accent);
    DrawTextRect(p.x + S(18), p.y, p.close_x - p.x - S(26), p.hdr_h,
                 title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    draw_button(p.close_x, p.close_y, p.close_w, p.close_h, tr("Close"), false);

    // Citation body text
    SetFont(g_app.font_regular, BLACK);
    DrawTextRect(p.body_x, p.body_y, p.body_w, p.body_h,
                 p.cit.text.c_str(), ALIGN_LEFT | VALIGN_TOP | DOTS);

    // Optional action buttons
    if (p.has_link)
    {
        std::string lbl = std::string(tr("Open: ")) + (p.cit.link_label.empty() ? p.cit.link_title : p.cit.link_label);
        draw_button(p.link_x, p.link_y, p.link_w, p.link_h, lbl.c_str(), false);
    }
    if (p.has_jump)
    {
        draw_button(p.jump_x, p.jump_y, p.jump_w, p.jump_h, tr("View in References"), false);
    }
}

struct DictPopupLayout
{
    int x, y, w, h;
    int hdr_h;
    int close_x, close_y, close_w, close_h;
    int body_x, body_y, body_w, body_h;
    int line_h;
    int lines_per_page;
    int picker_row_h;
    int picker_rows_per_page;

    // Footer action buttons
    int foot_y, foot_h;
    int prev_x, prev_w;
    int next_x, next_w;
    int dict_x, dict_w;
    int wiki_x, wiki_w;

    // Optional multi-page pager inside popup body
    bool has_pager;
    int pg_y, pg_h;
    int pg_prev_x, pg_prev_w;
    int pg_lbl_x, pg_lbl_w;
    int pg_next_x, pg_next_w;
};

std::vector<std::string> wrap_dict_text(const std::string &text, int max_w)
{
    std::vector<std::string> lines;
    if (text.empty() || max_w < 40) return lines;
    SetFont(g_app.font_regular, BLACK);

    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t nl = text.find('\n', pos);
        std::string para = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        if (para.empty())
        {
            lines.push_back("");
        }
        else
        {
            std::string cur;
            size_t i = 0;
            while (i < para.size())
            {
                while (i < para.size() && para[i] == ' ') i++;
                if (i >= para.size()) break;
                size_t j = i;
                while (j < para.size() && para[j] != ' ') j++;
                std::string word = para.substr(i, j - i);
                i = j;

                std::string cand = cur.empty() ? word : (cur + " " + word);
                if (StringWidth(cand.c_str()) <= max_w)
                {
                    cur = cand;
                }
                else
                {
                    if (!cur.empty())
                    {
                        lines.push_back(cur);
                        cur.clear();
                    }
                    if (StringWidth(word.c_str()) <= max_w)
                    {
                        cur = word;
                    }
                    else
                    {
                        // Break overlong word cleanly on UTF-8 boundaries
                        size_t wp = 0;
                        while (wp < word.size())
                        {
                            std::string chunk;
                            while (wp < word.size())
                            {
                                size_t np = utf8_next_char(word, wp);
                                std::string test = chunk + word.substr(wp, np - wp);
                                if (!chunk.empty() && StringWidth(test.c_str()) > max_w)
                                    break;
                                chunk = test;
                                wp = np;
                            }
                            if (wp < word.size())
                                lines.push_back(chunk);
                            else
                                cur = chunk;
                        }
                    }
                }
            }
            if (!cur.empty())
                lines.push_back(cur);
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return lines;
}

DictPopupLayout compute_dict_popup_layout(int *out_total_pages = NULL)
{
    DictPopupLayout d;
    memset(&d, 0, sizeof(d));

    int top_bound = g_app.ui.reader_top_bottom() + S(12);
    int bot_bound = g_app.height - g_app.ui.reader_bot_h - S(12);
    int avail_h = std::max(S(260), bot_bound - top_bound);

    int pad_x = S(24);
    d.w = std::min(g_app.width - 2 * pad_x, S(940));
    d.x = (g_app.width - d.w) / 2;

    // Occupy up to ~48% of reading viewport so the highlighted word & sentence stay visible
    d.h = std::min(avail_h, std::max(S(320), (avail_h * 48) / 100));

    int word_mid_y = g_app.dict_word_rect.y + g_app.dict_word_rect.h / 2;
    int view_mid_y = (top_bound + bot_bound) / 2;
    if (word_mid_y < view_mid_y)
        d.y = bot_bound - d.h; // word in top half -> anchor popup in bottom half
    else
        d.y = top_bound;       // word in bottom half -> anchor popup in top half

    d.hdr_h = S(64);
    d.close_w = S(96);
    d.close_h = S(42);
    d.close_x = d.x + d.w - S(12) - d.close_w;
    d.close_y = d.y + (d.hdr_h - d.close_h) / 2;

    int inner_pad = S(18);
    d.body_x = d.x + inner_pad;
    d.body_y = d.y + d.hdr_h + S(10);
    d.body_w = d.w - 2 * inner_pad;

    d.foot_h = S(50);
    d.foot_y = d.y + d.h - d.foot_h - S(12);

    int gap = S(8);
    int bw = (d.body_w - 3 * gap) / 4;
    d.prev_x = d.body_x;                  d.prev_w = bw;
    d.next_x = d.prev_x + bw + gap;       d.next_w = bw;
    d.dict_x = d.next_x + bw + gap;       d.dict_w = bw;
    d.wiki_x = d.dict_x + bw + gap;       d.wiki_w = d.body_w - 3 * (bw + gap);

    d.line_h = std::max(22, S(30));
    d.picker_row_h = std::max(44, S(54));

    int full_body_h = std::max(S(60), d.foot_y - d.body_y - S(10));
    int pager_reserve = S(48);

    if (g_app.dict_picker_open)
    {
        int rows_full = std::max(1, full_body_h / d.picker_row_h);
        int total_items = (int)g_app.dict_available.size();
        d.has_pager = (total_items > rows_full);
        d.body_h = d.has_pager ? std::max(d.picker_row_h, full_body_h - pager_reserve) : full_body_h;
        d.picker_rows_per_page = std::max(1, d.body_h / d.picker_row_h);
        int tp = std::max(1, (total_items + d.picker_rows_per_page - 1) / d.picker_rows_per_page);
        if (out_total_pages) *out_total_pages = tp;
    }
    else
    {
        std::vector<std::string> lines = wrap_dict_text(g_app.dict_definition, d.body_w);
        int lpp_full = std::max(1, full_body_h / d.line_h);
        d.has_pager = ((int)lines.size() > lpp_full);
        d.body_h = d.has_pager ? std::max(d.line_h, full_body_h - pager_reserve) : full_body_h;
        d.lines_per_page = std::max(1, d.body_h / d.line_h);
        int tp = std::max(1, ((int)lines.size() + d.lines_per_page - 1) / d.lines_per_page);
        if (out_total_pages) *out_total_pages = tp;
    }

    if (d.has_pager)
    {
        d.pg_h = S(38);
        d.pg_y = d.foot_y - d.pg_h - S(8);
        d.pg_prev_w = S(92);
        d.pg_next_w = S(92);
        d.pg_lbl_w = S(120);
        int total_pg_w = d.pg_prev_w + d.pg_lbl_w + d.pg_next_w + 2 * gap;
        int px = d.x + (d.w - total_pg_w) / 2;
        d.pg_prev_x = px;
        d.pg_lbl_x = px + d.pg_prev_w + gap;
        d.pg_next_x = d.pg_lbl_x + d.pg_lbl_w + gap;
    }

    return d;
}

void draw_dict_popup()
{
    int total_pages = 1;
    DictPopupLayout d = compute_dict_popup_layout(&total_pages);
    bool col = g_app.settings.color_mode;
    int accent = col ? 0x000050CC : BLACK;
    int hdr_bg = col ? 0x00E6F0FC : 0x00EFEFEF;

    FillArea(d.x - 3, d.y - 3, d.w + 6, d.h + 6, accent);
    FillArea(d.x, d.y, d.w, d.h, WHITE);

    // Header strip
    FillArea(d.x, d.y, d.w, d.hdr_h, hdr_bg);
    FillArea(d.x, d.y + d.hdr_h - 1, d.w, 1, col ? 0x00A8C4E0 : 0x00AAAAAA);

    int title_w = d.close_x - d.x - S(26);
    if (g_app.dict_picker_open)
    {
        SetFont(g_app.font_bold, accent);
        DrawTextRect(d.x + S(18), d.y, title_w, d.hdr_h,
                     tr("Select PocketBook Dictionary"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    else
    {
        std::string head = g_app.dict_headword.empty() ? g_app.dict_query_word : g_app.dict_headword;
        if (g_app.dict_match_status == LOOKUP_WORD_FOUND_SIMILAR)
            head += std::string("  ") + tr("(similar)");
        SetFont(g_app.font_bold, accent);
        DrawTextRect(d.x + S(18), d.y + S(4), title_w, d.hdr_h / 2 + S(2),
                     head.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        std::string sub = g_app.dict_active_name.empty() ? tr("Dictionary") : g_app.dict_active_name;
        SetFont(g_app.font_small, 0x00444444);
        DrawTextRect(d.x + S(18), d.y + d.hdr_h / 2 + S(2), title_w, d.hdr_h / 2 - S(6),
                     sub.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }

    draw_button(d.close_x, d.close_y, d.close_w, d.close_h, tr("Close"), false);

    // Body: either dictionary picker list or wrapped definition page
    if (g_app.dict_picker_open)
    {
        if (g_app.dict_picker_page < 0) g_app.dict_picker_page = 0;
        if (g_app.dict_picker_page >= total_pages) g_app.dict_picker_page = total_pages - 1;

        int start = g_app.dict_picker_page * d.picker_rows_per_page;
        int end = std::min((int)g_app.dict_available.size(), start + d.picker_rows_per_page);
        for (int i = start; i < end; i++)
        {
            int ry = d.body_y + (i - start) * d.picker_row_h;
            bool is_sel = (g_app.dict_available[(size_t)i] == g_app.dict_active_name);
            if (is_sel)
                FillArea(d.body_x, ry, d.body_w, d.picker_row_h - 2, col ? 0x00E6F0FC : 0x00E8E8E8);
            FillArea(d.body_x, ry + d.picker_row_h - 1, d.body_w, 1, 0x00CCCCCC);

            std::string lbl = is_sel ? ("• " + g_app.dict_available[(size_t)i]) : g_app.dict_available[(size_t)i];
            SetFont(is_sel ? g_app.font_bold : g_app.font_regular, is_sel ? accent : BLACK);
            DrawTextRect(d.body_x + S(10), ry, d.body_w - S(20), d.picker_row_h - 2,
                         lbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
        }
    }
    else
    {
        std::vector<std::string> lines = wrap_dict_text(g_app.dict_definition, d.body_w);
        if (g_app.dict_def_page < 0) g_app.dict_def_page = 0;
        if (g_app.dict_def_page >= total_pages) g_app.dict_def_page = total_pages - 1;

        int start = g_app.dict_def_page * d.lines_per_page;
        int end = std::min((int)lines.size(), start + d.lines_per_page);
        SetFont(g_app.font_regular, BLACK);
        for (int i = start; i < end; i++)
        {
            int ly = d.body_y + (i - start) * d.line_h;
            if (!lines[(size_t)i].empty())
                DrawString(d.body_x, ly, lines[(size_t)i].c_str());
        }
    }

    if (d.has_pager)
    {
        int cur_p = g_app.dict_picker_open ? g_app.dict_picker_page : g_app.dict_def_page;
        draw_button(d.pg_prev_x, d.pg_y, d.pg_prev_w, d.pg_h, tr("Pg <"), false, cur_p <= 0);
        draw_button(d.pg_next_x, d.pg_y, d.pg_next_w, d.pg_h, tr("Pg >"), false, cur_p >= total_pages - 1);
        char pbuf[32];
        snprintf(pbuf, sizeof(pbuf), "%d / %d", cur_p + 1, total_pages);
        SetFont(g_app.font_small, 0x00444444);
        DrawTextRect(d.pg_lbl_x, d.pg_y, d.pg_lbl_w, d.pg_h, pbuf, ALIGN_CENTER | VALIGN_MIDDLE);
    }

    // Footer buttons
    bool has_dict = !g_app.dict_active_name.empty();
    bool multi_dict = g_app.dict_available.size() > 1;
    draw_button(d.prev_x, d.foot_y, d.prev_w, d.foot_h, tr("< Word"), false, !has_dict || g_app.dict_picker_open);
    draw_button(d.next_x, d.foot_y, d.next_w, d.foot_h, tr("Word >"), false, !has_dict || g_app.dict_picker_open);
    draw_button(d.dict_x, d.foot_y, d.dict_w, d.foot_h,
                g_app.dict_picker_open ? tr("Back") : tr("Dict"), g_app.dict_picker_open, !multi_dict);
    draw_button(d.wiki_x, d.foot_y, d.wiki_w, d.foot_h, "Wiki", false);
}

struct FindBarLayout
{
    int bar_y, bar_h;
    int btn_y, btn_h;
    int qx, qw;
    int prev_x, prev_w;
    int cnt_x, cnt_w;
    int next_x, next_w;
    int close_x, close_w;
};

FindBarLayout compute_find_bar_layout()
{
    FindBarLayout f;
    f.bar_h = g_app.ui.reader_bot_h;
    f.bar_y = g_app.height - f.bar_h;
    int vpad = S(10);
    f.btn_h = f.bar_h - 2 * vpad;
    f.btn_y = f.bar_y + vpad;

    int pad = S(14);
    int gap = S(8);
    f.close_w = S(72);
    f.next_w  = S(72);
    f.cnt_w   = S(124);
    f.prev_w  = S(72);

    f.close_x = g_app.width - pad - f.close_w;
    f.next_x  = f.close_x - gap - f.next_w;
    f.cnt_x   = f.next_x - gap - f.cnt_w;
    f.prev_x  = f.cnt_x - gap - f.prev_w;

    f.qx = pad;
    f.qw = std::max(S(100), f.prev_x - gap - f.qx);
    return f;
}

int draw_article_screen()
{
    int pending_images = 0;
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int rtop = g_app.ui.reader_top_h;
    int rbot = g_app.ui.reader_bot_h;

    // 1. Reader Top Bar (exact same height & button height as Home/Overlay headers)
    FillArea(0, top_y, g_app.width, rtop, WHITE);
    FillArea(0, top_y + rtop - 2, g_app.width, 2, BLACK);

    int bh = g_app.ui.hdr_btn_h;
    int by = top_y + (rtop - bh) / 2;
    int pad_x = S(14);
    int gap_x = S(8);
    int back_w = S(72);
    int fwd_w = S(72);
    int home_w = S(96);
    int save_w = S(108);

    draw_button(pad_x, by, back_w, bh, "<", false, false);
    draw_button(pad_x + back_w + gap_x, by, fwd_w, bh, ">", false, g_app.forward_stack.empty());

    int right_x = g_app.width - pad_x - home_w;
    draw_button(right_x, by, home_w, bh, tr("Home"), false);

    int save_x = right_x - gap_x - save_w;
    int save_col = g_app.settings.color_mode ? 0x00008833 : BLACK;
    draw_button(save_x, by, save_w, bh, g_app.article_saved ? tr("Saved") : tr("Save"), g_app.article_saved, false, save_col);

    int title_x = pad_x + back_w + gap_x + fwd_w + S(14);
    int title_w = save_x - title_x - S(14);
    if (title_w > S(40))
    {
        std::string hdr = "[" + to_upper_ascii(g_app.raw_article.lang) + "] " + g_app.parsed_article.display_title;
        SetFont(g_app.font_bold, BLACK);
        DrawTextRect(title_x, top_y, title_w, rtop - 2, hdr.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }

    // 2. Article Page Content
    if (g_app.has_article && !g_app.paginated.pages.empty())
    {
        int p = g_app.article_page;
        if (p < 0) p = 0;
        if (p >= (int)g_app.paginated.pages.size()) p = (int)g_app.paginated.pages.size() - 1;
        g_app.article_page = p;

        render_layout_page(g_app.paginated.pages[(size_t)p], g_app.reader_fonts,
                           false, g_app.settings.color_mode, true, &pending_images,
                           g_app.find_active ? &g_app.find_matches : NULL,
                           g_app.find_active ? g_app.find_current_idx : -1, p,
                           g_app.dict_popup_open ? &g_app.dict_word_rect : NULL);
    }

    // 3. Reader Bottom Bar (or active Find-in-article bar)
    int bot_y = g_app.height - rbot;
    FillArea(0, bot_y, g_app.width, rbot, WHITE);
    FillArea(0, bot_y, g_app.width, 2, BLACK);

    if (g_app.find_active)
    {
        FindBarLayout fb = compute_find_bar_layout();
        bool col = g_app.settings.color_mode;
        int q_bg = col ? 0x00FFF8DC : 0x00F4F4F4;
        int q_bd = col ? 0x00CC6600 : BLACK;
        FillArea(fb.qx, fb.btn_y, fb.qw, fb.btn_h, q_bg);
        DrawRect(fb.qx, fb.btn_y, fb.qw, fb.btn_h, q_bd);

        std::string qlbl = std::string(tr("Find: ")) + g_app.find_query;
        SetFont(g_app.font_regular, BLACK);
        DrawTextRect(fb.qx + S(12), fb.btn_y, fb.qw - S(24), fb.btn_h,
                     qlbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        int n = (int)g_app.find_matches.size();
        bool no_matches = (n <= 0);
        draw_button(fb.prev_x, fb.btn_y, fb.prev_w, fb.btn_h, "<", false, no_matches);
        draw_button(fb.next_x, fb.btn_y, fb.next_w, fb.btn_h, ">", false, no_matches);

        char cbuf[48];
        if (no_matches)
            snprintf(cbuf, sizeof(cbuf), "0 / 0");
        else
            snprintf(cbuf, sizeof(cbuf), "%d / %d", g_app.find_current_idx + 1, n);
        draw_button(fb.cnt_x, fb.btn_y, fb.cnt_w, fb.btn_h, cbuf, false, no_matches);
        draw_button(fb.close_x, fb.btn_y, fb.close_w, fb.btn_h, "X", false);
    }
    else
    {
        int vpad = S(10);
        int bbh = rbot - 2 * vpad;
        int bby = bot_y + vpad;
        int pad = S(14);
        int gap = S(8);

        int nav_btn_w = S(72);
        int page_lbl_w = S(132);
        int right_nav_total = nav_btn_w * 2 + page_lbl_w + gap * 2;
        int left_avail = g_app.width - 2 * pad - right_nav_total - S(14);
        int tool_w = std::max(S(56), (left_avail - 4 * gap) / 5);

        draw_button(pad + 0 * (tool_w + gap), bby, tool_w, bbh, tr("TOC"), false, g_app.parsed_article.sections.empty());
        draw_button(pad + 1 * (tool_w + gap), bby, tool_w, bbh, "Aa", false);
        draw_button(pad + 2 * (tool_w + gap), bby, tool_w, bbh, tr("Lang"), false, g_app.sorted_langlinks.empty());
        draw_button(pad + 3 * (tool_w + gap), bby, tool_w, bbh, tr("Find"), false);
        draw_button(pad + 4 * (tool_w + gap), bby, tool_w, bbh, tr("Search"), false);

        int total_p = (int)g_app.paginated.pages.size();
        if (total_p < 1) total_p = 1;
        int nx_next = g_app.width - pad - nav_btn_w;
        int nx_lbl  = nx_next - gap - page_lbl_w;
        int nx_prev = nx_lbl - gap - nav_btn_w;

        draw_button(nx_prev, bby, nav_btn_w, bbh, "<", false, g_app.article_page <= 0);
        draw_button(nx_next, bby, nav_btn_w, bbh, ">", false, g_app.article_page >= total_p - 1);

        char pbuf[48];
        snprintf(pbuf, sizeof(pbuf), "%d / %d", g_app.article_page + 1, total_p);
        draw_button(nx_lbl, bby, page_lbl_w, bbh, pbuf, false, total_p <= 1);
    }

    if (g_app.citation_popup_open)
        draw_citation_popup();
    else if (g_app.dict_popup_open)
        draw_dict_popup();

    return pending_images;
}

std::string section_name_for_page(int page_idx)
{
    std::string best = "Introduction";
    int best_page = -1;
    for (size_t i = 0; i < g_app.parsed_article.sections.size(); i++)
    {
        const WikiSection &sec = g_app.parsed_article.sections[i];
        std::map<std::string, int>::const_iterator it = g_app.paginated.anchor_to_page.find(sec.anchor);
        if (it != g_app.paginated.anchor_to_page.end())
        {
            if (it->second <= page_idx && it->second >= best_page)
            {
                best_page = it->second;
                best = sec.number.empty() ? sec.title : (sec.number + " " + sec.title);
            }
        }
    }
    return best;
}

struct GotoPageLayout
{
    int pad;
    int w;
    int bar_x, bar_y, bar_w, bar_h;
    int step_y, step_h, step_gap;
    int act_y, act_h, act_gap;
};

GotoPageLayout compute_goto_layout()
{
    GotoPageLayout g;
    int top_y = g_app.ui.header_bottom();
    int avail_h = g_app.height - top_y;
    g.pad = S(40);
    g.w = std::min(g_app.width - 2 * g.pad, S(860));
    g.pad = (g_app.width - g.w) / 2;

    g.bar_x = g.pad;
    g.bar_w = g.w;
    g.bar_h = S(48);
    g.step_h = S(58);
    g.step_gap = S(10);
    g.act_h = S(64);
    g.act_gap = S(16);

    int block_h = S(120) + g.bar_h + S(34) + g.step_h + S(32) + g.act_h;
    int start_y = top_y + std::max(S(24), (avail_h - block_h) / 2);

    g.bar_y = start_y + S(120);
    g.step_y = g.bar_y + g.bar_h + S(34);
    g.act_y = g.step_y + g.step_h + S(32);
    return g;
}

void draw_goto_page_screen()
{
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int bh = g_app.ui.hdr_btn_h;

    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);
    draw_button(S(18), top_y + (hh - bh) / 2, S(116), bh, tr("< Back"), false);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(152), top_y, g_app.width - S(180), hh, tr("Go to Page"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    int total_p = (int)g_app.paginated.pages.size();
    if (total_p < 1) total_p = 1;
    if (g_app.goto_target_page < 0) g_app.goto_target_page = 0;
    if (g_app.goto_target_page >= total_p) g_app.goto_target_page = total_p - 1;

    GotoPageLayout g = compute_goto_layout();
    int pct = (total_p > 1) ? ((g_app.goto_target_page * 100) / (total_p - 1)) : 100;

    // 1. Target page title & percentage
    char title_buf[96];
    snprintf(title_buf, sizeof(title_buf), "Page %d of %d   (%d%%)",
             g_app.goto_target_page + 1, total_p, pct);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(g.pad, g.bar_y - S(114), g.w, S(44), title_buf, ALIGN_CENTER | VALIGN_MIDDLE);

    // 2. Nearest section name preview
    std::string sec_lbl = std::string(tr("Section: ")) + section_name_for_page(g_app.goto_target_page);
    SetFont(g_app.font_regular, g_app.settings.color_mode ? 0x001D4E89 : 0x00444444);
    DrawTextRect(g.pad, g.bar_y - S(62), g.w, S(38), sec_lbl.c_str(), ALIGN_CENTER | VALIGN_MIDDLE | DOTS);

    // 3. Touchable progress bar
    int accent = g_app.settings.color_mode ? 0x001D4E89 : BLACK;
    int track_bg = g_app.settings.color_mode ? 0x00E6EFF8 : 0x00EEEEEE;
    FillArea(g.bar_x, g.bar_y, g.bar_w, g.bar_h, track_bg);
    DrawRect(g.bar_x, g.bar_y, g.bar_w, g.bar_h, BLACK);
    DrawRect(g.bar_x + 1, g.bar_y + 1, g.bar_w - 2, g.bar_h - 2, BLACK);

    int fill_w = (total_p > 1) ? ((g.bar_w - 4) * g_app.goto_target_page) / (total_p - 1) : (g.bar_w - 4);
    if (fill_w > 0)
        FillArea(g.bar_x + 2, g.bar_y + 2, fill_w, g.bar_h - 4, accent);

    // Bold vertical thumb marker
    int thumb_w = std::max(S(10), 8);
    int thumb_x = g.bar_x + 2 + fill_w - thumb_w / 2;
    if (thumb_x < g.bar_x + 2) thumb_x = g.bar_x + 2;
    if (thumb_x > g.bar_x + g.bar_w - 2 - thumb_w) thumb_x = g.bar_x + g.bar_w - 2 - thumb_w;
    FillArea(thumb_x, g.bar_y - S(6), thumb_w, g.bar_h + S(12), BLACK);
    FillArea(thumb_x + 2, g.bar_y - S(4), thumb_w - 4, g.bar_h + S(8), WHITE);

    // 4. Quick step buttons: First | -10 | -1 | +1 | +10 | Last
    const char *step_labels[6] = {"First", "-10", "-1", "+1", "+10", "Last"};
    bool step_disabled[6] = {
        g_app.goto_target_page <= 0,
        g_app.goto_target_page <= 0,
        g_app.goto_target_page <= 0,
        g_app.goto_target_page >= total_p - 1,
        g_app.goto_target_page >= total_p - 1,
        g_app.goto_target_page >= total_p - 1
    };
    int sw = (g.w - 5 * g.step_gap) / 6;
    for (int i = 0; i < 6; i++)
    {
        draw_button(g.pad + i * (sw + g.step_gap), g.step_y, sw, g.step_h,
                    step_labels[i], false, step_disabled[i]);
    }

    // 5. Action row: Type Page # | Go to Page X
    int aw = (g.w - g.act_gap) / 2;
    draw_button(g.pad, g.act_y, aw, g.act_h, tr("Type Page #..."), false);
    char go_lbl[64];
    snprintf(go_lbl, sizeof(go_lbl), tr("Go to Page %d"), g_app.goto_target_page + 1);
    draw_button(g.pad + aw + g.act_gap, g.act_y, aw, g.act_h, go_lbl, true);
}

const ibitmap *current_viewer_bitmap()
{
    return g_app.viewer_bmp;
}

void draw_image_viewer_header()
{
    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int bh = g_app.ui.hdr_btn_h;
    int by = top_y + (hh - bh) / 2;
    bool is_anim = (g_app.viewer_gif.is_open() && g_app.viewer_gif.frame_count() > 1);

    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);
    draw_button(S(18), by, S(116), bh, tr("< Back"), false);

    int zoom_w = S(128);
    int zoom_x = g_app.width - S(18) - zoom_w;
    draw_button(zoom_x, by, zoom_w, bh,
                g_app.viewer_zoomed ? tr("Fit") : tr("Zoom 2x"), g_app.viewer_zoomed);

    int right_edge = zoom_x - S(12);
    if (is_anim)
    {
        int play_w = S(108);
        int play_x = zoom_x - S(10) - play_w;
        draw_button(play_x, by, play_w, bh,
                    g_app.viewer_gif_playing ? tr("Pause") : tr("Play"), !g_app.viewer_gif_playing);
        right_edge = play_x - S(12);
    }

    char vtitle[96];
    if (is_anim)
    {
        if (g_app.viewer_src_w > 0 && g_app.viewer_src_h > 0)
            snprintf(vtitle, sizeof(vtitle), "GIF %d/%d (%dx%d)",
                     g_app.viewer_gif.current_frame() + 1, g_app.viewer_gif.frame_count(),
                     g_app.viewer_src_w, g_app.viewer_src_h);
        else
            snprintf(vtitle, sizeof(vtitle), "GIF %d/%d",
                     g_app.viewer_gif.current_frame() + 1, g_app.viewer_gif.frame_count());
    }
    else if (g_app.viewer_src_w > 0 && g_app.viewer_src_h > 0)
        snprintf(vtitle, sizeof(vtitle), "Image (%dx%d)", g_app.viewer_src_w, g_app.viewer_src_h);
    else
        snprintf(vtitle, sizeof(vtitle), "%s", tr("Image Viewer"));

    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(152), top_y, std::max(S(60), right_edge - S(152)), hh,
                 vtitle, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
}

void draw_image_viewer_viewport(int &out_x, int &out_y, int &out_w, int &out_h)
{
    int cap_h = g_app.viewer_img_caption.empty() ? 0 : S(132);
    int pad = S(16);
    int area_x = pad;
    int area_y = g_app.ui.header_bottom() + pad;
    int area_w = std::max(120, g_app.width - 2 * pad);
    int area_h = std::max(120, g_app.height - g_app.ui.header_bottom() - cap_h - 2 * pad);

    FillArea(area_x - 2, area_y - 2, area_w + 4, area_h + 4, WHITE);
    out_x = area_x - 2;
    out_y = area_y - 2;
    out_w = area_w + 4;
    out_h = area_h + 4;

    const ibitmap *b = current_viewer_bitmap();
    if (b)
    {
        if (!g_app.viewer_zoomed || (b->width <= area_w && b->height <= area_h))
        {
            int bx = area_x + (area_w - b->width) / 2;
            int by_img = area_y + (area_h - b->height) / 2;
            DrawBitmap(bx, by_img, b);
            DrawRect(bx - 1, by_img - 1, b->width + 2, b->height + 2, 0x00888888);
        }
        else
        {
            int vis_w = std::min(area_w, (int)b->width);
            int vis_h = std::min(area_h, (int)b->height);
            int max_sx = std::max(0, (int)b->width - vis_w);
            int max_sy = std::max(0, (int)b->height - vis_h);
            int sx = (int)(g_app.viewer_pan_x * max_sx + 0.5);
            int sy = (int)(g_app.viewer_pan_y * max_sy + 0.5);
            if (sx < 0) sx = 0;
            if (sx > max_sx) sx = max_sx;
            if (sy < 0) sy = 0;
            if (sy > max_sy) sy = max_sy;

            int dx = area_x + (area_w - vis_w) / 2;
            int dy = area_y + (area_h - vis_h) / 2;
            DrawBitmapArea(dx, dy, b, sx, sy, vis_w, vis_h);
            DrawRect(dx - 1, dy - 1, vis_w + 2, vis_h + 2, BLACK);
        }
    }
}

void draw_image_viewer_screen()
{
    ClearScreen();
    draw_status_bar();
    draw_image_viewer_header();

    int vx = 0, vy = 0, vw = 0, vh = 0;
    draw_image_viewer_viewport(vx, vy, vw, vh);

    int cap_h = g_app.viewer_img_caption.empty() ? 0 : S(132);
    if (cap_h > 0)
    {
        int cy = g_app.height - cap_h;
        FillArea(0, cy, g_app.width, cap_h, g_app.settings.color_mode ? 0x00F5F7FA : 0x00F6F6F6);
        FillArea(0, cy, g_app.width, 1, 0x00AAAAAA);
        SetFont(g_app.font_small, 0x00222222);
        DrawTextRect(S(24), cy + S(12), g_app.width - S(48), cap_h - S(24),
                     g_app.viewer_img_caption.c_str(), ALIGN_LEFT | VALIGN_TOP | DOTS);
    }
}

void draw_toc_screen()
{
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int bh = g_app.ui.hdr_btn_h;

    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);
    draw_button(S(18), top_y + (hh - bh) / 2, S(116), bh, tr("< Back"), false);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(152), top_y, g_app.width - S(180), hh, tr("Table of Contents"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    int total = (int)g_app.parsed_article.sections.size() + 1;
    int rpp = overlay_rows_per_page();
    int total_pages = std::max(1, (total + rpp - 1) / rpp);
    if (g_app.toc_page >= total_pages) g_app.toc_page = total_pages - 1;
    if (g_app.toc_page < 0) g_app.toc_page = 0;

    int rh = overlay_row_height();
    int list_top = g_app.ui.header_bottom();
    int start = g_app.toc_page * rpp;
    int end = std::min(total, start + rpp);

    for (int idx = start; idx < end; idx++)
    {
        int ry = list_top + (idx - start) * rh;
        FillArea(S(20), ry + rh - 1, g_app.width - S(40), 1, 0x00CCCCCC);

        if (idx == 0)
        {
            SetFont(g_app.font_bold, BLACK);
            DrawTextRect(S(28), ry, g_app.width - S(140), rh, tr("Top of Article (Introduction)"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
            SetFont(g_app.font_small, 0x00555555);
            DrawTextRect(g_app.width - S(110), ry, S(86), rh, "p. 1", ALIGN_RIGHT | VALIGN_MIDDLE);
        }
        else
        {
            const WikiSection &sec = g_app.parsed_article.sections[(size_t)(idx - 1)];
            int indent = S(28) + std::min(sec.level - 1, 3) * S(32);
            std::string label = sec.number.empty() ? sec.title : (sec.number + "  " + sec.title);

            SetFont(sec.level <= 1 ? g_app.font_bold : g_app.font_regular, BLACK);
            DrawTextRect(indent, ry, g_app.width - indent - S(116), rh, label.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

            int pnum = -1;
            std::map<std::string, int>::const_iterator it = g_app.paginated.anchor_to_page.find(sec.anchor);
            if (it != g_app.paginated.anchor_to_page.end())
                pnum = it->second + 1;
            if (pnum > 0)
            {
                char pb[32];
                snprintf(pb, sizeof(pb), "p. %d", pnum);
                SetFont(g_app.font_small, 0x00555555);
                DrawTextRect(g_app.width - S(110), ry, S(86), rh, pb, ALIGN_RIGHT | VALIGN_MIDDLE);
            }
        }
    }

    draw_footer_pagination(g_app.toc_page, total_pages, tr("Sections"));
}

void draw_langs_screen()
{
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int bh = g_app.ui.hdr_btn_h;
    int list_top = g_app.ui.header_bottom();

    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);
    draw_button(S(18), top_y + (hh - bh) / 2, S(116), bh, tr("< Back"), false);

    const char *hdr = g_app.langs_for_ui
                          ? tr("Select UI Language")
                          : (g_app.langs_for_article
                                 ? tr("Read Article In Another Language")
                                 : tr("Select Wikipedia Language"));
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(152), top_y, g_app.width - S(180), hh, hdr, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    int rh = overlay_row_height();
    int rpp = overlay_rows_per_page();

    if (g_app.langs_for_ui)
    {
        int total = i18n_lang_count();
        int total_pages = std::max(1, (total + rpp - 1) / rpp);
        if (g_app.langs_page >= total_pages) g_app.langs_page = total_pages - 1;
        if (g_app.langs_page < 0) g_app.langs_page = 0;

        int start = g_app.langs_page * rpp;
        int end = std::min(total, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            int ry = list_top + (idx - start) * rh;
            FillArea(S(20), ry + rh - 1, g_app.width - S(40), 1, 0x00CCCCCC);

            bool active = (g_app.settings.ui_lang == i18n_lang_code(idx));
            if (active)
                FillArea(S(16), ry + S(4), g_app.width - S(32), rh - S(8),
                         g_app.settings.color_mode ? 0x00E6EFF8 : 0x00EFEFEF);

            std::string lbl = std::string(i18n_lang_name(idx)) + " (" + i18n_lang_code(idx) + ")";
            SetFont(active ? g_app.font_bold : g_app.font_regular, BLACK);
            DrawTextRect(S(32), ry, g_app.width - S(180), rh, lbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE);

            if (active)
            {
                SetFont(g_app.font_bold, g_app.settings.color_mode ? 0x000050CC : BLACK);
                DrawTextRect(g_app.width - S(160), ry, S(130), rh, tr("[Active]"), ALIGN_RIGHT | VALIGN_MIDDLE);
            }
        }
        draw_footer_pagination(g_app.langs_page, total_pages, tr("Languages"));
    }
    else if (!g_app.langs_for_article)
    {
        int total = HOME_LANG_PRESET_COUNT + 1;
        int total_pages = std::max(1, (total + rpp - 1) / rpp);
        if (g_app.langs_page >= total_pages) g_app.langs_page = total_pages - 1;
        if (g_app.langs_page < 0) g_app.langs_page = 0;

        int start = g_app.langs_page * rpp;
        int end = std::min(total, start + rpp);

        for (int idx = start; idx < end; idx++)
        {
            int ry = list_top + (idx - start) * rh;
            FillArea(S(20), ry + rh - 1, g_app.width - S(40), 1, 0x00CCCCCC);

            if (idx < HOME_LANG_PRESET_COUNT)
            {
                bool active = (g_app.settings.lang == HOME_LANG_PRESETS[idx].code);
                if (active)
                    FillArea(S(16), ry + S(4), g_app.width - S(32), rh - S(8),
                             g_app.settings.color_mode ? 0x00E6EFF8 : 0x00EFEFEF);

                SetFont(active ? g_app.font_bold : g_app.font_regular, BLACK);
                DrawTextRect(S(32), ry, g_app.width - S(180), rh, HOME_LANG_PRESETS[idx].label, ALIGN_LEFT | VALIGN_MIDDLE);

                if (active)
                {
                    SetFont(g_app.font_bold, g_app.settings.color_mode ? 0x001D4E89 : BLACK);
                    DrawTextRect(g_app.width - S(160), ry, S(130), rh, tr("[Active]"), ALIGN_RIGHT | VALIGN_MIDDLE);
                }
            }
            else
            {
                SetFont(g_app.font_bold, BLACK);
                DrawTextRect(S(32), ry, g_app.width - S(64), rh, tr("Other language code (e.g. nl, pt, sv)..."), ALIGN_LEFT | VALIGN_MIDDLE);
            }
        }
        draw_footer_pagination(g_app.langs_page, total_pages, tr("Languages"));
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
            int ry = list_top + (idx - start) * rh;
            FillArea(S(20), ry + rh - 1, g_app.width - S(40), 1, 0x00CCCCCC);

            int badge_w = S(64);
            int badge_h = S(34);
            draw_badge(S(24), ry + (rh - badge_h) / 2, badge_w, badge_h, to_upper_ascii(ll.lang).c_str());

            std::string lbl = ll.autonym + "  -  " + ll.title;
            bool preferred = (ll.lang == "en" || ll.lang == "cs");
            SetFont(preferred ? g_app.font_bold : g_app.font_regular, BLACK);
            DrawTextRect(S(24) + badge_w + S(16), ry, g_app.width - badge_w - S(64), rh, lbl.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
        }
        draw_footer_pagination(g_app.langs_page, total_pages, tr("Translations"));
    }
}

struct SettingsLayout
{
    bool landscape;
    int pad;
    int col_gap;
    int col_w;
    int col1_x;
    int col2_x;
    int bh;
    int gap;

    // Rectangles (x, y, w, h) for each control group
    int font_x, font_y, font_w;
    int face_x, face_y, face_w;
    int img_x, img_y, img_w;
    int ref_x, ref_y, ref_w;
    int stat_x, stat_y, stat_w;
    int disc_x, disc_y, disc_w;
    int colm_x, colm_y, colm_w;
    int refr_x, refr_y, refr_w;
    int lang_x, lang_y, lang_w;
    int uilang_x, uilang_y, uilang_w;
    int reload_x, reload_y, reload_w;
    bool has_reload;
    int stor_x, stor_y, stor_w;
    int note_x, note_y, note_w;
};

SettingsLayout compute_settings_layout()
{
    SettingsLayout s;
    s.landscape = (g_app.width > g_app.height);
    s.pad = S(32);
    s.gap = S(12);
    s.has_reload = (g_app.return_state == STATE_ARTICLE && g_app.has_article);
    int top_content = g_app.ui.header_bottom();

    if (s.landscape)
    {
        s.col_gap = S(36);
        s.col_w = (g_app.width - 2 * s.pad - s.col_gap) / 2;
        s.col1_x = s.pad;
        s.col2_x = s.pad + s.col_w + s.col_gap;
        bool tight = (g_app.height < S(900));
        s.bh = tight ? S(42) : S(48);
        int lbl_h = S(28);
        int sec_gap = tight ? S(10) : S(14);

        // Left column: Font Size, Typeface, Inline Images, References, Status Bar + Home Discovery
        int ly = top_content + S(14);
        s.font_x = s.col1_x; s.font_w = s.col_w; s.font_y = ly + lbl_h;
        ly = s.font_y + s.bh + sec_gap;

        s.face_x = s.col1_x; s.face_w = s.col_w; s.face_y = ly + lbl_h;
        ly = s.face_y + s.bh + sec_gap;

        s.img_x = s.col1_x; s.img_w = s.col_w; s.img_y = ly + lbl_h;
        ly = s.img_y + s.bh + sec_gap;

        s.ref_x = s.col1_x; s.ref_w = s.col_w; s.ref_y = ly + lbl_h;
        ly = s.ref_y + s.bh + sec_gap;

        int half_w = (s.col_w - s.gap) / 2;
        s.stat_x = s.col1_x; s.stat_w = half_w; s.stat_y = ly + lbl_h;
        s.disc_x = s.col1_x + half_w + s.gap; s.disc_w = s.col_w - half_w - s.gap; s.disc_y = s.stat_y;

        // Right column: Display Mode, E-Ink Full Refresh, Wikipedia Language, UI Language, Actions
        int ry = top_content + S(14);
        s.colm_x = s.col2_x; s.colm_w = s.col_w; s.colm_y = ry + lbl_h;
        ry = s.colm_y + s.bh + sec_gap;

        s.refr_x = s.col2_x; s.refr_w = s.col_w; s.refr_y = ry + lbl_h;
        ry = s.refr_y + s.bh + sec_gap;

        s.lang_x = s.col2_x; s.lang_w = s.col_w; s.lang_y = ry + lbl_h;
        ry = s.lang_y + s.bh + sec_gap;

        s.uilang_x = s.col2_x; s.uilang_w = s.col_w; s.uilang_y = ry + lbl_h;
        ry = s.uilang_y + s.bh + sec_gap;

        if (s.has_reload)
        {
            s.reload_x = s.col2_x; s.reload_w = s.col_w; s.reload_y = ry + lbl_h;
            ry = s.reload_y + s.bh + S(10);
            s.stor_x = s.col2_x; s.stor_w = s.col_w; s.stor_y = ry;
        }
        else
        {
            s.reload_x = s.reload_y = s.reload_w = 0;
            s.stor_x = s.col2_x; s.stor_w = s.col_w; s.stor_y = ry + lbl_h;
        }

        s.note_x = s.pad;
        s.note_w = g_app.width - 2 * s.pad;
        s.note_y = std::max(s.stat_y + s.bh, s.stor_y + s.bh) + S(12);
    }
    else
    {
        s.col_gap = 0;
        s.col_w = g_app.width - 2 * s.pad;
        s.col1_x = s.pad;
        s.col2_x = s.pad;
        s.bh = S(42);
        int lbl_h = S(24);
        int sec_gap = S(8);

        int y = top_content + S(10);
        s.font_x = s.pad; s.font_w = s.col_w; s.font_y = y + lbl_h;
        y = s.font_y + s.bh + sec_gap;

        s.face_x = s.pad; s.face_w = s.col_w; s.face_y = y + lbl_h;
        y = s.face_y + s.bh + sec_gap;

        s.img_x = s.pad; s.img_w = s.col_w; s.img_y = y + lbl_h;
        y = s.img_y + s.bh + sec_gap;

        s.ref_x = s.pad; s.ref_w = s.col_w; s.ref_y = y + lbl_h;
        y = s.ref_y + s.bh + sec_gap;

        s.colm_x = s.pad; s.colm_w = s.col_w; s.colm_y = y + lbl_h;
        y = s.colm_y + s.bh + sec_gap;

        s.refr_x = s.pad; s.refr_w = s.col_w; s.refr_y = y + lbl_h;
        y = s.refr_y + s.bh + sec_gap;

        int half_w = (s.col_w - s.gap) / 2;
        s.stat_x = s.pad; s.stat_w = half_w; s.stat_y = y + lbl_h;
        s.disc_x = s.pad + half_w + s.gap; s.disc_w = s.col_w - half_w - s.gap; s.disc_y = s.stat_y;
        y = s.stat_y + s.bh + sec_gap;

        s.lang_x = s.pad; s.lang_w = s.col_w; s.lang_y = y + lbl_h;
        y = s.lang_y + s.bh + sec_gap;

        s.uilang_x = s.pad; s.uilang_w = s.col_w; s.uilang_y = y + lbl_h;
        y = s.uilang_y + s.bh + S(16);

        if (s.has_reload)
        {
            s.reload_x = s.pad; s.reload_w = s.col_w; s.reload_y = y;
            y += s.bh + S(8);
        }
        else
        {
            s.reload_x = s.reload_y = s.reload_w = 0;
        }

        s.stor_x = s.pad; s.stor_w = s.col_w; s.stor_y = y;
        s.note_x = s.pad; s.note_w = s.col_w; s.note_y = s.stor_y + s.bh + S(6);
    }

    return s;
}

void draw_settings_screen()
{
    ClearScreen();
    draw_status_bar();

    int top_y = g_app.ui.header_top();
    int hh = g_app.ui.header_h;
    int bh = g_app.ui.hdr_btn_h;

    FillArea(0, top_y, g_app.width, hh, WHITE);
    FillArea(0, top_y + hh - 2, g_app.width, 2, BLACK);
    draw_button(S(18), top_y + (hh - bh) / 2, S(116), bh, tr("< Back"), false);
    SetFont(g_app.font_title, BLACK);
    DrawTextRect(S(152), top_y, g_app.width - S(180), hh, tr("Reading & App Settings"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

    SettingsLayout s = compute_settings_layout();
    int lbl_off = s.landscape ? S(28) : S(24);
    int lbl_h = S(24);

    // 1. Font Size
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.font_x, s.font_y - lbl_off, s.font_w, lbl_h, tr("Font Size"), ALIGN_LEFT | VALIGN_MIDDLE);
    const char *sz_labels[4] = {tr("Small"), tr("Medium"), tr("Large"), "XL"};
    int bw4 = (s.font_w - 3 * s.gap) / 4;
    for (int i = 0; i < 4; i++)
        draw_button(s.font_x + i * (bw4 + s.gap), s.font_y, bw4, s.bh, sz_labels[i], g_app.settings.font_size_idx == i);

    // 2. Typeface
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.face_x, s.face_y - lbl_off, s.face_w, lbl_h, tr("Typeface"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw2_f = (s.face_w - s.gap) / 2;
    draw_button(s.face_x, s.face_y, bw2_f, s.bh, tr("Serif (Book)"), g_app.settings.use_serif);
    draw_button(s.face_x + bw2_f + s.gap, s.face_y, bw2_f, s.bh, tr("Sans-Serif"), !g_app.settings.use_serif);

    // 3. Inline Images
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.img_x, s.img_y - lbl_off, s.img_w, lbl_h, tr("Inline Images"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw2_i = (s.img_w - s.gap) / 2;
    draw_button(s.img_x, s.img_y, bw2_i, s.bh, tr("Show Images"), g_app.settings.show_images);
    draw_button(s.img_x + bw2_i + s.gap, s.img_y, bw2_i, s.bh, tr("Text Only"), !g_app.settings.show_images);

    // 4. References & Footnotes
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.ref_x, s.ref_y - lbl_off, s.ref_w, lbl_h, tr("References & Footnotes"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw3_r = (s.ref_w - 2 * s.gap) / 3;
    draw_button(s.ref_x, s.ref_y, bw3_r, s.bh, tr("Off"), g_app.settings.ref_mode == 0);
    draw_button(s.ref_x + bw3_r + s.gap, s.ref_y, bw3_r, s.bh, tr("Popups"), g_app.settings.ref_mode == 1);
    draw_button(s.ref_x + 2 * (bw3_r + s.gap), s.ref_y, bw3_r, s.bh, tr("Full"), g_app.settings.ref_mode == 2);

    // 5. Display Mode (RGB Color / Grayscale)
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.colm_x, s.colm_y - lbl_off, s.colm_w, lbl_h, tr("Display Mode"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw2_c = (s.colm_w - s.gap) / 2;
    draw_button(s.colm_x, s.colm_y, bw2_c, s.bh, tr("Color (RGB)"), g_app.settings.color_mode);
    draw_button(s.colm_x + bw2_c + s.gap, s.colm_y, bw2_c, s.bh, tr("Grayscale"), !g_app.settings.color_mode);

    // 6. E-Ink Full Refresh Cadence
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.refr_x, s.refr_y - lbl_off, s.refr_w, lbl_h, tr("E-Ink Full Refresh"), ALIGN_LEFT | VALIGN_MIDDLE);
    static const int REFR_VALS[5] = {1, 3, 5, 10, 0};
    const char *refr_lbls[5] = {tr("Every"), tr("3 pg"), tr("5 pg"), tr("10 pg"), tr("Never")};
    int bw5_rf = (s.refr_w - 4 * s.gap) / 5;
    for (int i = 0; i < 5; i++)
    {
        int rx = s.refr_x + i * (bw5_rf + s.gap);
        int rw = (i == 4) ? (s.refr_x + s.refr_w - rx) : bw5_rf;
        draw_button(rx, s.refr_y, rw, s.bh, refr_lbls[i], g_app.settings.full_refresh_every == REFR_VALS[i]);
    }

    // 7. Status Bar & Home Discovery (side-by-side compact toggles)
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.stat_x, s.stat_y - lbl_off, s.stat_w, lbl_h, tr("Top Status Bar"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    int bw2_st = (s.stat_w - s.gap) / 2;
    draw_button(s.stat_x, s.stat_y, bw2_st, s.bh, tr("Show"), g_app.settings.show_status_bar);
    draw_button(s.stat_x + bw2_st + s.gap, s.stat_y, s.stat_w - bw2_st - s.gap, s.bh, tr("Hide"), !g_app.settings.show_status_bar);

    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.disc_x, s.disc_y - lbl_off, s.disc_w, lbl_h, tr("Home Discovery"), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    int bw2_dc = (s.disc_w - s.gap) / 2;
    draw_button(s.disc_x, s.disc_y, bw2_dc, s.bh, tr("On"), g_app.settings.show_discovery);
    draw_button(s.disc_x + bw2_dc + s.gap, s.disc_y, s.disc_w - bw2_dc - s.gap, s.bh, tr("Off"), !g_app.settings.show_discovery);

    // 8. Default Wikipedia Language
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.lang_x, s.lang_y - lbl_off, s.lang_w, lbl_h, tr("Default Wikipedia Language"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw3 = (s.lang_w - 2 * s.gap) / 3;
    draw_button(s.lang_x, s.lang_y, bw3, s.bh, "English (EN)", g_app.settings.lang == "en");
    draw_button(s.lang_x + bw3 + s.gap, s.lang_y, bw3, s.bh, "Čeština (CS)", g_app.settings.lang == "cs");
    std::string other_lbl = (g_app.settings.lang != "en" && g_app.settings.lang != "cs")
                                ? (std::string(tr("Other...")) + " (" + to_upper_ascii(g_app.settings.lang) + ")")
                                : tr("Other...");
    draw_button(s.lang_x + 2 * (bw3 + s.gap), s.lang_y, s.lang_w - 2 * (bw3 + s.gap), s.bh, other_lbl.c_str(),
                g_app.settings.lang != "en" && g_app.settings.lang != "cs");

    // 9. UI Language
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(s.uilang_x, s.uilang_y - lbl_off, s.uilang_w, lbl_h, tr("UI Language"), ALIGN_LEFT | VALIGN_MIDDLE);
    int bw3_ui = (s.uilang_w - 2 * s.gap) / 3;
    draw_button(s.uilang_x, s.uilang_y, bw3_ui, s.bh, "English", g_app.settings.ui_lang == "en");
    draw_button(s.uilang_x + bw3_ui + s.gap, s.uilang_y, bw3_ui, s.bh, "Čeština", g_app.settings.ui_lang == "cs");
    bool ui_other = (g_app.settings.ui_lang != "en" && g_app.settings.ui_lang != "cs");
    std::string ui_other_lbl = ui_other
                                   ? (std::string(i18n_lang_name(i18n_get_lang_index())))
                                   : tr("Other...");
    draw_button(s.uilang_x + 2 * (bw3_ui + s.gap), s.uilang_y, s.uilang_w - 2 * (bw3_ui + s.gap), s.bh,
                ui_other_lbl.c_str(), ui_other);

    // 10. Article / Storage Actions
    if (s.landscape)
    {
        SetFont(g_app.font_bold, BLACK);
        int act_lbl_y = (s.has_reload ? s.reload_y : s.stor_y) - lbl_off;
        DrawTextRect(s.stor_x, act_lbl_y, s.stor_w, lbl_h, tr("Article & Storage"), ALIGN_LEFT | VALIGN_MIDDLE);
    }
    else
    {
        FillArea(s.pad, s.uilang_y + s.bh + S(10), s.col_w, 1, 0x00AAAAAA);
    }

    if (s.has_reload)
        draw_button(s.reload_x, s.reload_y, s.reload_w, s.bh, tr("Reload Current Article from Wikipedia"), false);

    int bw2_s = (s.stor_w - s.gap) / 2;
    draw_button(s.stor_x, s.stor_y, bw2_s, s.bh, tr("Clear History"), false);
    draw_button(s.stor_x + bw2_s + s.gap, s.stor_y, s.stor_w - bw2_s - s.gap, s.bh, tr("Clear Unsaved Cache"), false);

    icanvas *cv = GetCanvas();
    int fb_bpp = cv ? cv->depth : 0;
    char note_buf[200];
    snprintf(note_buf, sizeof(note_buf),
             tr("Note: Clearing cache keeps Saved Offline articles intact.  (Display: %d-bit)"), fb_bpp);
    SetFont(g_app.font_small, 0x00555555);
    DrawTextRect(s.note_x, s.note_y, s.note_w, S(34), note_buf, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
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
        clear_home_search();
        ui_draw_current_screen(true);
        return;
    }
    perform_search(q);
}

void on_find_keyboard_done(char *text)
{
    if (!text)
    {
        ui_draw_current_screen(true);
        return;
    }
    std::string q = trim_whitespace(text);
    if (q.empty())
    {
        g_app.find_query.clear();
        clear_find_in_article();
        ui_draw_current_screen(true);
        return;
    }
    start_find_in_article(q);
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
    load_discovery_feed_if_needed(false, false);
    g_app.state = g_app.return_state;
    ui_draw_current_screen(true);
    Message(ICON_INFORMATION, "Language set",
            ("Active Wikipedia: " + g_app.settings.lang + ".wikipedia.org").c_str(), 2000);
}

void on_goto_page_keyboard_done(char *text)
{
    if (!text || !text[0])
    {
        ui_draw_current_screen(true);
        return;
    }
    int total_p = (int)g_app.paginated.pages.size();
    if (total_p < 1) total_p = 1;
    int p = atoi(text);
    if (p < 1) p = 1;
    if (p > total_p) p = total_p;

    g_app.article_page = p - 1;
    storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
    g_app.state = STATE_ARTICLE;
    ui_draw_current_screen(true);
}

// ============================================================================
// Tap handlers per screen
// ============================================================================
void handle_home_tap(int x, int y)
{
    int hb = g_app.ui.header_bottom();
    int sh = g_app.ui.search_h;
    int fh = g_app.ui.footer_h;

    // 1. Header
    if (y < hb)
    {
        int exit_w = S(108);
        int lang_w = S(136);
        int pad_r = S(20);
        int gap_h = S(16);
        if (x >= g_app.width - exit_w - pad_r)
        {
            CloseApp();
            return;
        }
        if (x >= g_app.width - exit_w - lang_w - pad_r - gap_h)
        {
            g_app.langs_for_article = false;
            g_app.langs_for_ui = false;
            g_app.langs_page = 0;
            g_app.return_state = STATE_HOME;
            g_app.state = STATE_LANGS;
            ui_draw_current_screen(true);
            return;
        }
        return;
    }

    // 2. Search bar
    if (y < hb + sh)
    {
        HomeSearchBarLayout sb = compute_home_search_bar_layout();
        if (sb.has_clear && x >= sb.clr_x - S(4) && x < sb.sbtn_x - S(4))
        {
            clear_home_search();
            ui_draw_current_screen(false);
            return;
        }
        ui_open_search_keyboard(true);
        return;
    }

    // 3. Tabs / Actions bar
    if (y < home_tabs_bottom())
    {
        int pad = S(16);
        int gap = S(10);
        int bw = (g_app.width - 2 * pad - 4 * gap) / 5;
        int idx = (x - pad) / (bw + gap);
        if (idx < 0 || idx > 4) return;

        if (idx == 0) // Results / Discover
        {
            if (g_app.search_results.empty() && g_app.search_suggestion.empty() &&
                g_app.search_exact_title.empty() && g_app.home_tab == TAB_SEARCH &&
                !home_has_discovery_feed())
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

    // 3b. Search suggestion / exact-title shortcut banners
    if (g_app.home_tab == TAB_SEARCH && y < home_list_y())
    {
        int rel_y = y - home_tabs_bottom();
        int brh = home_search_banner_row_h();
        int slot = rel_y / brh;
        std::string slang = g_app.search_lang.empty() ? g_app.settings.lang : g_app.search_lang;

        if (!g_app.search_suggestion.empty())
        {
            if (slot == 0)
            {
                std::string sug = g_app.search_suggestion;
                perform_search(sug);
                return;
            }
            slot--;
        }
        if (!g_app.search_exact_title.empty() && slot == 0)
        {
            std::string exact = g_app.search_exact_title;
            open_article(slang, exact, false, false);
            return;
        }
        return;
    }

    // 3c. Compact Featured Article banner on Saved tab (page 0)
    if (home_shows_saved_featured_strip() && y < home_list_y())
    {
        int pad_b = S(18);
        int more_w = S(92);
        int more_x = g_app.width - pad_b - more_w;
        if (x >= more_x - S(6))
        {
            // Switch to full Discovery view
            g_app.search_results.clear();
            g_app.search_suggestion.clear();
            g_app.search_exact_title.clear();
            g_app.home_tab = TAB_SEARCH;
            g_app.home_page = 0;
            ui_draw_current_screen(true);
        }
        else
        {
            open_article(g_app.discovery_feed.lang, g_app.discovery_feed.featured.title, false, false);
        }
        return;
    }

    // 4. Footer pagination
    if (y >= g_app.height - fh)
    {
        int btn_w = std::min(S(190), g_app.width / 4);
        if (x < btn_w + S(30))
            ui_handle_prev_key();
        else if (x > g_app.width - btn_w - S(30))
            ui_handle_next_key();
        return;
    }

    // 4b. Full Home Discovery Feed tap handling (empty Search tab)
    if (home_shows_full_discovery())
    {
        HomeDiscoveryLayout d = compute_home_discovery_layout();
        auto in_r = [](int px, int py, int rx, int ry, int rw, int rh) {
            return px >= rx && px <= rx + rw && py >= ry && py <= ry + rh;
        };
        if (!home_has_discovery_feed())
        {
            if (in_r(x, y, d.load_x, d.load_y, d.load_w, d.load_h))
                load_discovery_feed_if_needed(true, true);
            return;
        }
        if (in_r(x, y, d.ref_x - S(6), d.hdr_y, d.ref_w + S(12), d.hdr_h))
        {
            load_discovery_feed_if_needed(true, true);
            return;
        }
        if (d.has_feat && in_r(x, y, d.x, d.feat_y, d.w, d.feat_h))
        {
            open_article(g_app.discovery_feed.lang, g_app.discovery_feed.featured.title, false, false);
            return;
        }
        if (d.otd_count > 0 && y >= d.otd_y && y < d.otd_y + d.otd_count * d.otd_row_h)
        {
            int row = (y - d.otd_y) / d.otd_row_h;
            if (row >= 0 && row < d.otd_count)
            {
                const WikiOnThisDayItem &it = g_app.discovery_feed.on_this_day[(size_t)row];
                open_article(g_app.discovery_feed.lang, it.article_title, false, false);
            }
            return;
        }
        return;
    }

    // 5. List rows
    int row = (y - home_list_y()) / home_row_height();
    int idx = g_app.home_page * home_rows_per_page() + row;
    if (row < 0 || idx < 0 || idx >= home_item_count())
        return;

    if (g_app.home_tab == TAB_SEARCH)
    {
        std::string slang = g_app.search_lang.empty() ? g_app.settings.lang : g_app.search_lang;
        std::string title = g_app.search_results[(size_t)idx].title;
        open_article(slang, title, false, false);
    }
    else if (g_app.home_tab == TAB_SAVED)
    {
        SavedArticleMeta m = g_app.saved_list[(size_t)idx];
        int rm_w = S(112);
        if (x >= g_app.width - rm_w - S(28))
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
    // If the inline Footnote Popup card is open, handle popup buttons or dismiss on tap outside
    if (g_app.citation_popup_open)
    {
        CitationPopupLayout p = compute_citation_popup_layout();
        auto in_r = [](int px, int py, int rx, int ry, int rw, int rh) {
            return px >= rx && px <= rx + rw && py >= ry && py <= ry + rh;
        };

        if (in_r(x, y, p.close_x - S(8), p.close_y - S(8), p.close_w + S(16), p.close_h + S(16)))
        {
            g_app.citation_popup_open = false;
            ui_draw_current_screen(false);
            return;
        }
        if (p.has_link && in_r(x, y, p.link_x, p.link_y, p.link_w, p.link_h))
        {
            std::string target = p.cit.link_title;
            g_app.citation_popup_open = false;
            open_article(g_app.raw_article.lang, target, true, false);
            return;
        }
        if (p.has_jump && in_r(x, y, p.jump_x, p.jump_y, p.jump_w, p.jump_h))
        {
            std::map<std::string, int>::const_iterator it =
                g_app.paginated.anchor_to_page.find(p.cit.id);
            g_app.citation_popup_open = false;
            if (it != g_app.paginated.anchor_to_page.end())
            {
                g_app.article_page = it->second;
                storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            }
            ui_draw_current_screen(true);
            return;
        }
        // Tap outside popup card dismisses it cleanly
        if (!in_r(x, y, p.x, p.y, p.w, p.h))
        {
            g_app.citation_popup_open = false;
            ui_draw_current_screen(false);
        }
        return;
    }

    // Active dictionary lookup popup captures taps
    if (g_app.dict_popup_open)
    {
        int total_pages = 1;
        DictPopupLayout d = compute_dict_popup_layout(&total_pages);
        auto in_r = [](int px, int py, int rx, int ry, int rw, int rh) {
            return px >= rx && px <= rx + rw && py >= ry && py <= ry + rh;
        };

        if (in_r(x, y, d.close_x - S(6), d.close_y - S(6), d.close_w + S(12), d.close_h + S(12)))
        {
            close_dictionary_popup();
            ui_draw_current_screen(false);
            return;
        }
        if (d.has_pager)
        {
            if (in_r(x, y, d.pg_prev_x, d.pg_y, d.pg_prev_w, d.pg_h))
            {
                int &cur_p = g_app.dict_picker_open ? g_app.dict_picker_page : g_app.dict_def_page;
                if (cur_p > 0)
                {
                    cur_p--;
                    ui_draw_current_screen(false);
                }
                return;
            }
            if (in_r(x, y, d.pg_next_x, d.pg_y, d.pg_next_w, d.pg_h))
            {
                int &cur_p = g_app.dict_picker_open ? g_app.dict_picker_page : g_app.dict_def_page;
                if (cur_p + 1 < total_pages)
                {
                    cur_p++;
                    ui_draw_current_screen(false);
                }
                return;
            }
        }
        if (g_app.dict_picker_open &&
            in_r(x, y, d.body_x, d.body_y, d.body_w, d.body_h))
        {
            int row = (y - d.body_y) / d.picker_row_h;
            int idx = g_app.dict_picker_page * d.picker_rows_per_page + row;
            if (row >= 0 && idx >= 0 && idx < (int)g_app.dict_available.size())
            {
                dict_select_dictionary(g_app.dict_available[(size_t)idx]);
            }
            return;
        }
        if (in_r(x, y, d.prev_x, d.foot_y, d.prev_w, d.foot_h))
        {
            if (!g_app.dict_picker_open)
                dict_step_entry(-1);
            return;
        }
        if (in_r(x, y, d.next_x, d.foot_y, d.next_w, d.foot_h))
        {
            if (!g_app.dict_picker_open)
                dict_step_entry(1);
            return;
        }
        if (in_r(x, y, d.dict_x, d.foot_y, d.dict_w, d.foot_h))
        {
            if (g_app.dict_available.size() > 1)
            {
                g_app.dict_picker_open = !g_app.dict_picker_open;
                g_app.dict_picker_page = 0;
                ui_draw_current_screen(false);
            }
            return;
        }
        if (in_r(x, y, d.wiki_x, d.foot_y, d.wiki_w, d.foot_h))
        {
            std::string q = g_app.dict_headword.empty() ? g_app.dict_query_word : g_app.dict_headword;
            close_dictionary_popup();
            perform_search(q);
            return;
        }
        // Tap outside popup card dismisses it cleanly
        if (!in_r(x, y, d.x, d.y, d.w, d.h))
        {
            close_dictionary_popup();
            ui_draw_current_screen(false);
        }
        return;
    }

    int rtop_end = g_app.ui.reader_top_bottom();
    int rbot = g_app.ui.reader_bot_h;

    // 1. Reader Top Bar
    if (y < rtop_end)
    {
        int pad_x = S(14);
        int gap_x = S(8);
        int back_w = S(72);
        int fwd_w = S(72);
        int home_w = S(96);
        int save_w = S(108);
        int right_x = g_app.width - pad_x - home_w;
        int save_x = right_x - gap_x - save_w;

        if (x < pad_x + back_w + S(4))
        {
            ui_handle_back_key();
            return;
        }
        if (x < pad_x + back_w + gap_x + fwd_w + S(4))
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
        if (x >= right_x - S(4))
        {
            if (g_app.has_article)
                storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            refresh_home_lists();
            g_app.state = STATE_HOME;
            ui_draw_current_screen(true);
            return;
        }
        if (x >= save_x - S(4))
        {
            toggle_save_current_article();
            return;
        }
        return;
    }

    // 2. Reader Bottom Bar (or active Find-in-article bar)
    if (y >= g_app.height - rbot)
    {
        if (g_app.find_active)
        {
            FindBarLayout fb = compute_find_bar_layout();
            if (x >= fb.close_x - S(4))
            {
                clear_find_in_article();
                ui_draw_current_screen(true);
                return;
            }
            if (x >= fb.next_x - S(4))
            {
                step_find_in_article(1);
                return;
            }
            if (x >= fb.cnt_x - S(4))
            {
                // Re-center on current match's page if user paged away
                if (!g_app.find_matches.empty() && g_app.find_current_idx >= 0 &&
                    g_app.find_current_idx < (int)g_app.find_matches.size())
                {
                    int target_p = g_app.find_matches[(size_t)g_app.find_current_idx].page;
                    if (g_app.article_page != target_p)
                    {
                        g_app.article_page = target_p;
                        storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
                        ui_draw_current_screen(true);
                    }
                }
                return;
            }
            if (x >= fb.prev_x - S(4))
            {
                step_find_in_article(-1);
                return;
            }
            if (x >= fb.qx && x <= fb.qx + fb.qw)
            {
                ui_open_find_keyboard();
                return;
            }
            return;
        }

        int pad = S(14);
        int gap = S(8);
        int nav_btn_w = S(72);
        int page_lbl_w = S(132);
        int right_nav_total = nav_btn_w * 2 + page_lbl_w + gap * 2;
        int left_avail = g_app.width - 2 * pad - right_nav_total - S(14);
        int tool_w = std::max(S(56), (left_avail - 4 * gap) / 5);

        int nx_next = g_app.width - pad - nav_btn_w;
        int nx_lbl  = nx_next - gap - page_lbl_w;
        int nx_prev = nx_lbl - gap - nav_btn_w;

        if (x >= nx_next - S(4))
        {
            ui_handle_next_key();
            return;
        }
        if (x >= nx_lbl && x < nx_next - S(4))
        {
            if (g_app.paginated.pages.size() > 1)
            {
                g_app.goto_target_page = g_app.article_page;
                g_app.state = STATE_GOTO_PAGE;
                ui_draw_current_screen(true);
            }
            return;
        }
        if (x >= nx_prev - S(4) && x < nx_lbl)
        {
            ui_handle_prev_key();
            return;
        }
        if (x < pad + 5 * (tool_w + gap))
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
                g_app.langs_for_ui = false;
                g_app.langs_page = 0;
                g_app.return_state = STATE_ARTICLE;
                g_app.state = STATE_LANGS;
                ui_draw_current_screen(true);
            }
            else if (idx == 3)
            {
                ui_open_find_keyboard();
            }
            else if (idx == 4)
            {
                ui_open_search_keyboard(false);
            }
        }
        return;
    }

    // 3. Reading area: first check inline citations, then wikilinks, toggles, and inline images!
    if (g_app.has_article && g_app.article_page >= 0 &&
        g_app.article_page < (int)g_app.paginated.pages.size())
    {
        const LayoutPage &pg = g_app.paginated.pages[(size_t)g_app.article_page];
        for (size_t i = 0; i < pg.citations.size(); i++)
        {
            const PageCitationHitbox &chb = pg.citations[i];
            if (x >= chb.x && x <= chb.x + chb.w && y >= chb.y && y <= chb.y + chb.h)
            {
                g_app.citation_popup_open = true;
                g_app.citation_popup_id = chb.cite_id;
                g_app.citation_popup_label = chb.label;
                ui_draw_current_screen(false);
                return;
            }
        }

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

        for (size_t i = 0; i < pg.toggles.size(); i++)
        {
            const PageToggleHitbox &thb = pg.toggles[i];
            if (x >= thb.x && x <= thb.x + thb.w && y >= thb.y && y <= thb.y + thb.h)
            {
                toggle_collapsible_group(thb.group_id);
                return;
            }
        }

        for (size_t i = 0; i < pg.images.size(); i++)
        {
            const PageImageSlot &slot = pg.images[i];
            if (x >= slot.x && x <= slot.x + slot.w && y >= slot.y && y <= slot.y + slot.h)
            {
                open_image_viewer(slot.url, slot.caption);
                return;
            }
        }
    }

    // 4. Edge tap page navigation (left 28% = Prev, right 28% = Next)
    if (x < (g_app.width * 28) / 100)
        ui_handle_prev_key();
    else if (x > (g_app.width * 72) / 100)
        ui_handle_next_key();
}

void handle_image_viewer_tap(int x, int y)
{
    int hb = g_app.ui.header_bottom();
    if (y < hb)
    {
        int zoom_w = S(128);
        int zoom_x = g_app.width - S(18) - zoom_w;
        bool is_anim = (g_app.viewer_gif.is_open() && g_app.viewer_gif.frame_count() > 1);
        if (x < S(160))
        {
            close_image_viewer();
            g_app.state = STATE_ARTICLE;
            ui_draw_current_screen(true);
            return;
        }
        if (x >= zoom_x)
        {
            g_app.viewer_zoomed = !g_app.viewer_zoomed;
            if (!g_app.viewer_zoomed)
            {
                g_app.viewer_pan_x = 0.5;
                g_app.viewer_pan_y = 0.5;
            }
            rebuild_image_viewer_bitmap();
            ui_draw_current_screen(true);
            return;
        }
        if (is_anim)
        {
            int play_w = S(108);
            int play_x = zoom_x - S(10) - play_w;
            if (x >= play_x && x < zoom_x)
            {
                viewer_gif_toggle_play();
                return;
            }
        }
        return;
    }

    int cap_h = g_app.viewer_img_caption.empty() ? 0 : S(132);
    int pad = S(16);
    int area_x = pad;
    int area_y = hb + pad;
    int area_w = std::max(120, g_app.width - 2 * pad);
    int area_h = std::max(120, g_app.height - hb - cap_h - 2 * pad);

    if (y >= area_y && y <= area_y + area_h && x >= area_x && x <= area_x + area_w)
    {
        double rx = (double)(x - area_x) / (double)area_w;
        double ry = (double)(y - area_y) / (double)area_h;
        if (rx < 0.0) rx = 0.0;
        if (rx > 1.0) rx = 1.0;
        if (ry < 0.0) ry = 0.0;
        if (ry > 1.0) ry = 1.0;

        if (!g_app.viewer_zoomed)
        {
            g_app.viewer_zoomed = true;
            g_app.viewer_pan_x = rx;
            g_app.viewer_pan_y = ry;
            rebuild_image_viewer_bitmap();
            ui_draw_current_screen(true);
        }
    }
}

void handle_goto_page_tap(int x, int y)
{
    if (y < g_app.ui.header_bottom())
    {
        if (x < S(160))
        {
            g_app.state = STATE_ARTICLE;
            ui_draw_current_screen(true);
        }
        return;
    }

    int total_p = (int)g_app.paginated.pages.size();
    if (total_p < 1) total_p = 1;
    GotoPageLayout g = compute_goto_layout();

    // 1. Progress bar tap (generous vertical tolerance +/- 16px)
    if (y >= g.bar_y - S(16) && y <= g.bar_y + g.bar_h + S(16) &&
        x >= g.bar_x - S(12) && x <= g.bar_x + g.bar_w + S(12))
    {
        double ratio = (double)(x - g.bar_x) / (double)std::max(1, g.bar_w);
        if (ratio < 0.0) ratio = 0.0;
        if (ratio > 1.0) ratio = 1.0;
        int tgt = (int)(ratio * (total_p - 1) + 0.5);
        if (tgt != g_app.goto_target_page)
        {
            g_app.goto_target_page = tgt;
            ui_draw_current_screen(false);
        }
        return;
    }

    // 2. Quick step buttons: First | -10 | -1 | +1 | +10 | Last
    if (y >= g.step_y && y <= g.step_y + g.step_h && x >= g.pad && x <= g.pad + g.w)
    {
        int sw = (g.w - 5 * g.step_gap) / 6;
        int idx = (x - g.pad) / (sw + g.step_gap);
        int nxt = g_app.goto_target_page;
        if (idx == 0) nxt = 0;
        else if (idx == 1) nxt -= 10;
        else if (idx == 2) nxt -= 1;
        else if (idx == 3) nxt += 1;
        else if (idx == 4) nxt += 10;
        else if (idx == 5) nxt = total_p - 1;

        if (nxt < 0) nxt = 0;
        if (nxt >= total_p) nxt = total_p - 1;
        if (nxt != g_app.goto_target_page)
        {
            g_app.goto_target_page = nxt;
            ui_draw_current_screen(false);
        }
        return;
    }

    // 3. Action buttons: Type Page # | Go to Page X
    if (y >= g.act_y && y <= g.act_y + g.act_h && x >= g.pad && x <= g.pad + g.w)
    {
        int aw = (g.w - g.act_gap) / 2;
        if (x < g.pad + aw + g.act_gap / 2)
        {
            snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%d", g_app.goto_target_page + 1);
            char prompt[64];
            snprintf(prompt, sizeof(prompt), "Go to page (1 - %d)", total_p);
            OpenKeyboard(prompt, g_app.kbd_buf, 8, KBD_NUMERIC, on_goto_page_keyboard_done);
        }
        else
        {
            g_app.article_page = g_app.goto_target_page;
            storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            g_app.state = STATE_ARTICLE;
            ui_draw_current_screen(true);
        }
    }
}

void handle_toc_tap(int x, int y)
{
    int hb = g_app.ui.header_bottom();
    int fh = g_app.ui.footer_h;
    if (y < hb)
    {
        if (x < S(160))
        {
            g_app.state = STATE_ARTICLE;
            ui_draw_current_screen(true);
        }
        return;
    }
    if (y >= g_app.height - fh)
    {
        int btn_w = std::min(S(190), g_app.width / 4);
        if (x < btn_w + S(30)) ui_handle_prev_key();
        else if (x > g_app.width - btn_w - S(30)) ui_handle_next_key();
        return;
    }

    int row = (y - hb) / overlay_row_height();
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
    int hb = g_app.ui.header_bottom();
    int fh = g_app.ui.footer_h;
    if (y < hb)
    {
        if (x < S(160))
        {
            g_app.state = g_app.langs_for_ui ? STATE_SETTINGS : g_app.return_state;
            g_app.langs_for_ui = false;
            ui_draw_current_screen(true);
        }
        return;
    }
    if (y >= g_app.height - fh)
    {
        int btn_w = std::min(S(190), g_app.width / 4);
        if (x < btn_w + S(30)) ui_handle_prev_key();
        else if (x > g_app.width - btn_w - S(30)) ui_handle_next_key();
        return;
    }

    int row = (y - hb) / overlay_row_height();
    int idx = g_app.langs_page * overlay_rows_per_page() + row;
    if (row < 0 || idx < 0) return;

    if (g_app.langs_for_ui)
    {
        if (idx < i18n_lang_count())
        {
            g_app.settings.ui_lang = i18n_lang_code(idx);
            i18n_set_lang(g_app.settings.ui_lang);
            storage_save_settings(g_app.settings);
            g_app.langs_for_ui = false;
            g_app.state = STATE_SETTINGS;
            ui_draw_current_screen(true);
        }
    }
    else if (!g_app.langs_for_article)
    {
        if (idx < HOME_LANG_PRESET_COUNT)
        {
            g_app.settings.lang = HOME_LANG_PRESETS[idx].code;
            storage_save_settings(g_app.settings);
            load_discovery_feed_if_needed(false, false);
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
    if (y < g_app.ui.header_bottom())
    {
        if (x < S(160))
        {
            g_app.state = g_app.return_state;
            ui_draw_current_screen(true);
        }
        return;
    }

    SettingsLayout s = compute_settings_layout();
    auto in_rect = [](int px, int py, int rx, int ry, int rw, int rh) {
        return px >= rx && px <= rx + rw && py >= ry && py <= ry + rh;
    };

    if (in_rect(x, y, s.font_x, s.font_y, s.font_w, s.bh))
    {
        int bw4 = (s.font_w - 3 * s.gap) / 4;
        int idx = (x - s.font_x) / (bw4 + s.gap);
        if (idx >= 0 && idx < 4 && g_app.settings.font_size_idx != idx)
        {
            g_app.settings.font_size_idx = idx;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.face_x, s.face_y, s.face_w, s.bh))
    {
        int bw2 = (s.face_w - s.gap) / 2;
        bool serif = (x < s.face_x + bw2 + s.gap / 2);
        if (g_app.settings.use_serif != serif)
        {
            g_app.settings.use_serif = serif;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.img_x, s.img_y, s.img_w, s.bh))
    {
        int bw2 = (s.img_w - s.gap) / 2;
        bool imgs = (x < s.img_x + bw2 + s.gap / 2);
        if (g_app.settings.show_images != imgs)
        {
            g_app.settings.show_images = imgs;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.ref_x, s.ref_y, s.ref_w, s.bh))
    {
        int bw3 = (s.ref_w - 2 * s.gap) / 3;
        int idx = (x - s.ref_x) / (bw3 + s.gap);
        if (idx >= 0 && idx <= 2 && g_app.settings.ref_mode != idx)
        {
            g_app.settings.ref_mode = idx;
            storage_save_settings(g_app.settings);
            reparse_and_repaginate_current_article();
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.colm_x, s.colm_y, s.colm_w, s.bh))
    {
        int bw2 = (s.colm_w - s.gap) / 2;
        bool col = (x < s.colm_x + bw2 + s.gap / 2);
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

    if (in_rect(x, y, s.refr_x, s.refr_y, s.refr_w, s.bh))
    {
        static const int REFR_VALS[5] = {1, 3, 5, 10, 0};
        int bw5 = (s.refr_w - 4 * s.gap) / 5;
        int idx = (x - s.refr_x) / (bw5 + s.gap);
        if (idx > 4) idx = 4;
        if (idx >= 0 && g_app.settings.full_refresh_every != REFR_VALS[idx])
        {
            g_app.settings.full_refresh_every = REFR_VALS[idx];
            g_app.partial_flip_count = 0;
            storage_save_settings(g_app.settings);
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.stat_x, s.stat_y, s.stat_w, s.bh))
    {
        int bw2 = (s.stat_w - s.gap) / 2;
        bool show = (x < s.stat_x + bw2 + s.gap / 2);
        if (g_app.settings.show_status_bar != show)
        {
            g_app.settings.show_status_bar = show;
            storage_save_settings(g_app.settings);
            reload_reader_fonts_and_repaginate();
            ui_draw_current_screen(true);
        }
        return;
    }

    if (in_rect(x, y, s.disc_x, s.disc_y, s.disc_w, s.bh))
    {
        int bw2 = (s.disc_w - s.gap) / 2;
        bool on = (x < s.disc_x + bw2 + s.gap / 2);
        if (g_app.settings.show_discovery != on)
        {
            g_app.settings.show_discovery = on;
            storage_save_settings(g_app.settings);
            if (on)
                load_discovery_feed_if_needed(false, false);
            else
                g_app.discovery_loaded = false;
            ui_draw_current_screen(false);
        }
        return;
    }

    if (in_rect(x, y, s.lang_x, s.lang_y, s.lang_w, s.bh))
    {
        int bw3 = (s.lang_w - 2 * s.gap) / 3;
        int idx = (x - s.lang_x) / (bw3 + s.gap);
        if (idx == 0)
        {
            g_app.settings.lang = "en";
            storage_save_settings(g_app.settings);
            load_discovery_feed_if_needed(false, false);
            ui_draw_current_screen(false);
        }
        else if (idx == 1)
        {
            g_app.settings.lang = "cs";
            storage_save_settings(g_app.settings);
            load_discovery_feed_if_needed(false, false);
            ui_draw_current_screen(false);
        }
        else if (idx == 2)
        {
            g_app.langs_for_article = false;
            g_app.langs_for_ui = false;
            g_app.langs_page = 0;
            g_app.state = STATE_LANGS;
            ui_draw_current_screen(true);
        }
        return;
    }

    if (in_rect(x, y, s.uilang_x, s.uilang_y, s.uilang_w, s.bh))
    {
        int bw3 = (s.uilang_w - 2 * s.gap) / 3;
        int idx = (x - s.uilang_x) / (bw3 + s.gap);
        if (idx == 0)
        {
            if (g_app.settings.ui_lang != "en")
            {
                g_app.settings.ui_lang = "en";
                i18n_set_lang("en");
                storage_save_settings(g_app.settings);
                ui_draw_current_screen(false);
            }
        }
        else if (idx == 1)
        {
            if (g_app.settings.ui_lang != "cs")
            {
                g_app.settings.ui_lang = "cs";
                i18n_set_lang("cs");
                storage_save_settings(g_app.settings);
                ui_draw_current_screen(false);
            }
        }
        else if (idx == 2)
        {
            g_app.langs_for_article = false;
            g_app.langs_for_ui = true;
            g_app.langs_page = 0;
            g_app.state = STATE_LANGS;
            ui_draw_current_screen(true);
        }
        return;
    }

    if (s.has_reload && in_rect(x, y, s.reload_x, s.reload_y, s.reload_w, s.bh))
    {
        g_app.state = STATE_ARTICLE;
        open_article(g_app.raw_article.lang, g_app.raw_article.title, false, true);
        return;
    }

    if (in_rect(x, y, s.stor_x, s.stor_y, s.stor_w, s.bh))
    {
        int bw2 = (s.stor_w - s.gap) / 2;
        if (x < s.stor_x + bw2 + s.gap / 2)
        {
            int ans = DialogSynchro(ICON_QUESTION, tr("Clear History"),
                                    tr("Clear all reading history entries?"), tr("Remove"), tr("Cancel"), NULL);
            if (ans == 1)
            {
                storage_clear_history();
                refresh_home_lists();
                Message(ICON_INFORMATION, tr("Done"), tr("Reading history cleared."), 1600);
            }
            ui_draw_current_screen(true);
        }
        else
        {
            int ans = DialogSynchro(ICON_QUESTION, tr("Clear Cache"),
                                    tr("Clear cached articles and images? Saved articles will be kept."),
                                    tr("Remove"), tr("Cancel"), NULL);
            if (ans == 1)
            {
                storage_clear_unsaved_cache();
                image_memcache_clear();
                Message(ICON_INFORMATION, tr("Done"), tr("Unsaved cache cleared."), 1600);
            }
            ui_draw_current_screen(true);
        }
    }
}
} // namespace

void ui_show_status_banner(const std::string &msg)
{
    int box_w = std::min(g_app.width - S(80), S(740));
    int box_h = S(112);
    int bx = (g_app.width - box_w) / 2;
    int by = (g_app.height - box_h) / 2;

    FillArea(bx - 3, by - 3, box_w + 6, box_h + 6, BLACK);
    FillArea(bx, by, box_w, box_h, WHITE);
    SetFont(g_app.font_bold, BLACK);
    DrawTextRect(bx + S(24), by, box_w - S(48), box_h, msg.c_str(), ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
    PartialUpdate(bx - 3, by - 3, box_w + 6, box_h + 6);
}

void ui_draw_current_screen(bool full_refresh)
{
    int pending_images = 0;
    switch (g_app.state)
    {
    case STATE_HOME:       draw_home_screen(); break;
    case STATE_ARTICLE:    pending_images = draw_article_screen(); break;
    case STATE_TOC:        draw_toc_screen(); break;
    case STATE_LANGS:      draw_langs_screen(); break;
    case STATE_SETTINGS:   draw_settings_screen(); break;
    case STATE_GOTO_PAGE:  draw_goto_page_screen(); break;
    case STATE_IMAGE_VIEW: draw_image_viewer_screen(); break;
    }

    if (full_refresh)
    {
        FullUpdate();
    }
    else
    {
        SoftUpdate();
    }

    // Pass 2: progressively fetch & draw any uncached inline images with localized PartialUpdate
    if (pending_images > 0 && g_app.state == STATE_ARTICLE &&
        g_app.has_article && g_app.article_page >= 0 &&
        g_app.article_page < (int)g_app.paginated.pages.size())
    {
        load_and_render_pending_images(g_app.paginated.pages[(size_t)g_app.article_page],
                                       g_app.reader_fonts, g_app.settings.color_mode);
        if (g_app.citation_popup_open)
        {
            draw_citation_popup();
            SoftUpdate();
        }
    }
}

void ui_refresh_status_bar_if_changed()
{
#ifdef WIKI_SIMULATOR
    if (g_app.ui.status_h <= 0) return;
    StatusSnapshot cur = read_status_snapshot();
    if (cur != g_last_status)
    {
        draw_status_bar();
        PartialUpdate(0, 0, g_app.width, g_app.ui.status_h);
    }
#endif
}

void ui_refresh_image_viewer_frame(bool fast_a2)
{
    if (g_app.state != STATE_IMAGE_VIEW) return;
    int vx = 0, vy = 0, vw = 0, vh = 0;
#ifndef WIKI_SIMULATOR
    if (fast_a2)
    {
        // Fast Dynamic A2 animation/pan update on PocketBook e-ink (matching pbdoom):
        // update ONLY the image viewport without stalling on a second header refresh.
        draw_image_viewer_viewport(vx, vy, vw, vh);
        DynamicUpdateA2(vx, vy, vw, vh);
        return;
    }
#else
    (void)fast_a2;
#endif
    draw_image_viewer_header();
    PartialUpdate(0, g_app.ui.header_top(), g_app.width, g_app.ui.header_h);
    draw_image_viewer_viewport(vx, vy, vw, vh);
    PartialUpdate(vx, vy, vw, vh);
}

bool ui_apply_image_viewer_drag(double start_pan_x, double start_pan_y, int dx, int dy)
{
    if (g_app.state != STATE_IMAGE_VIEW || !g_app.viewer_zoomed)
        return false;
    const ibitmap *b = current_viewer_bitmap();
    if (!b) return false;

    int cap_h = g_app.viewer_img_caption.empty() ? 0 : S(132);
    int pad = S(16);
    int area_w = std::max(120, g_app.width - 2 * pad);
    int area_h = std::max(120, g_app.height - g_app.ui.header_bottom() - cap_h - 2 * pad);
    int vis_w = std::min(area_w, (int)b->width);
    int vis_h = std::min(area_h, (int)b->height);
    int max_sx = std::max(0, (int)b->width - vis_w);
    int max_sy = std::max(0, (int)b->height - vis_h);

    double nx = start_pan_x;
    double ny = start_pan_y;
    if (max_sx > 0)
        nx -= (double)dx / (double)max_sx;
    if (max_sy > 0)
        ny -= (double)dy / (double)max_sy;

    if (nx < 0.0) nx = 0.0;
    if (nx > 1.0) nx = 1.0;
    if (ny < 0.0) ny = 0.0;
    if (ny > 1.0) ny = 1.0;

    bool changed = (std::abs(nx - g_app.viewer_pan_x) > 1e-4 ||
                    std::abs(ny - g_app.viewer_pan_y) > 1e-4);
    g_app.viewer_pan_x = nx;
    g_app.viewer_pan_y = ny;
    return changed;
}

void ui_handle_tap(int x, int y)
{
#ifdef WIKI_SIMULATOR
    // Desktop simulator mock status strip tap
    if (g_app.ui.status_h > 0 && y < g_app.ui.status_h)
    {
        if (x < g_app.width / 3)
        {
            iv_netinfo *ni = NetInfo();
            if (ni && ni->connected)
            {
                OpenNetworkInfo();
            }
            else
            {
                NetConnect2(NULL, true);
                draw_status_bar();
                PartialUpdate(0, 0, g_app.width, g_app.ui.status_h);
            }
        }
        else
        {
            OpenControlPanel(NULL);
        }
        return;
    }
#else
    // On PocketBook hardware, taps in the native top system panel are handled by InkView itself.
    if (g_app.ui.status_h > 0 && y < g_app.ui.status_h)
        return;
#endif

    switch (g_app.state)
    {
    case STATE_HOME:      handle_home_tap(x, y); break;
    case STATE_ARTICLE:   handle_article_tap(x, y); break;
    case STATE_TOC:       handle_toc_tap(x, y); break;
    case STATE_LANGS:     handle_langs_tap(x, y); break;
    case STATE_SETTINGS:  handle_settings_tap(x, y); break;
    case STATE_GOTO_PAGE:  handle_goto_page_tap(x, y); break;
    case STATE_IMAGE_VIEW: handle_image_viewer_tap(x, y); break;
    }
}

void ui_handle_long_press(int x, int y)
{
    // Long-press on Saved item offers to remove it
    if (g_app.state == STATE_HOME && g_app.home_tab == TAB_SAVED &&
        y >= home_list_y() && y < g_app.height - g_app.ui.footer_h)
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
        return;
    }

    // Long-press on a word in Article view opens native PocketBook dictionary lookup
    if (g_app.state == STATE_ARTICLE && g_app.has_article &&
        !g_app.citation_popup_open && !g_app.dict_popup_open &&
        y >= g_app.ui.reader_top_bottom() && y < g_app.height - g_app.ui.reader_bot_h &&
        g_app.article_page >= 0 && g_app.article_page < (int)g_app.paginated.pages.size())
    {
        const LayoutPage &pg = g_app.paginated.pages[(size_t)g_app.article_page];
        PageWordHit hit;
        if (find_word_at_point(pg, g_app.reader_fonts, x, y, hit))
        {
            open_dictionary_for_word(hit.word, hit.rect);
        }
    }
}

void ui_handle_prev_key()
{
    if (g_app.state == STATE_ARTICLE)
    {
        if (g_app.citation_popup_open)
        {
            g_app.citation_popup_open = false;
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.dict_popup_open)
        {
            int &cur_p = g_app.dict_picker_open ? g_app.dict_picker_page : g_app.dict_def_page;
            if (cur_p > 0)
                cur_p--;
            else
                close_dictionary_popup();
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.article_page > 0)
        {
            g_app.article_page--;
            storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            ui_draw_current_screen(should_full_refresh_on_flip());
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
    else if (g_app.state == STATE_GOTO_PAGE)
    {
        if (g_app.goto_target_page > 0)
        {
            g_app.goto_target_page--;
            ui_draw_current_screen(false);
        }
    }
    else if (g_app.state == STATE_IMAGE_VIEW && g_app.viewer_gif.is_open() && g_app.viewer_gif.frame_count() > 1)
    {
        viewer_gif_step(-1);
    }
}

void ui_handle_next_key()
{
    if (g_app.state == STATE_ARTICLE)
    {
        if (g_app.citation_popup_open)
        {
            g_app.citation_popup_open = false;
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.dict_popup_open)
        {
            int total_pages = 1;
            compute_dict_popup_layout(&total_pages);
            int &cur_p = g_app.dict_picker_open ? g_app.dict_picker_page : g_app.dict_def_page;
            if (cur_p + 1 < total_pages)
                cur_p++;
            else
                close_dictionary_popup();
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.article_page + 1 < (int)g_app.paginated.pages.size())
        {
            g_app.article_page++;
            storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
            ui_draw_current_screen(should_full_refresh_on_flip());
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
        int total = g_app.langs_for_ui
                        ? i18n_lang_count()
                        : (g_app.langs_for_article ? (int)g_app.sorted_langlinks.size() : (HOME_LANG_PRESET_COUNT + 1));
        int tp = std::max(1, (total + overlay_rows_per_page() - 1) / overlay_rows_per_page());
        if (g_app.langs_page + 1 < tp)
        {
            g_app.langs_page++;
            ui_draw_current_screen(true);
        }
    }
    else if (g_app.state == STATE_GOTO_PAGE)
    {
        int total_p = (int)g_app.paginated.pages.size();
        if (g_app.goto_target_page + 1 < total_p)
        {
            g_app.goto_target_page++;
            ui_draw_current_screen(false);
        }
    }
    else if (g_app.state == STATE_IMAGE_VIEW && g_app.viewer_gif.is_open() && g_app.viewer_gif.frame_count() > 1)
    {
        viewer_gif_step(1);
    }
}

void ui_handle_back_key()
{
    if (g_app.state == STATE_IMAGE_VIEW)
    {
        close_image_viewer();
        g_app.state = STATE_ARTICLE;
        ui_draw_current_screen(true);
        return;
    }
    if (g_app.state == STATE_TOC || g_app.state == STATE_GOTO_PAGE)
    {
        g_app.state = STATE_ARTICLE;
        ui_draw_current_screen(true);
        return;
    }
    if (g_app.state == STATE_LANGS || g_app.state == STATE_SETTINGS)
    {
        if (g_app.state == STATE_LANGS && g_app.langs_for_ui)
        {
            g_app.langs_for_ui = false;
            g_app.state = STATE_SETTINGS;
        }
        else
        {
            g_app.state = g_app.return_state;
        }
        ui_draw_current_screen(true);
        return;
    }
    if (g_app.state == STATE_ARTICLE)
    {
        if (g_app.citation_popup_open)
        {
            g_app.citation_popup_open = false;
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.dict_popup_open)
        {
            if (g_app.dict_picker_open)
                g_app.dict_picker_open = false;
            else
                close_dictionary_popup();
            ui_draw_current_screen(false);
            return;
        }
        if (g_app.find_active)
        {
            clear_find_in_article();
            ui_draw_current_screen(true);
            return;
        }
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

void ui_open_search_keyboard(bool prefill)
{
    if (prefill)
        snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%s", g_app.last_search_query.c_str());
    else
        g_app.kbd_buf[0] = '\0';
    std::string prompt = std::string(tr("Search Wikipedia")) + " (" + to_upper_ascii(g_app.settings.lang) + ")";
    OpenKeyboard(prompt.c_str(), g_app.kbd_buf, (int)sizeof(g_app.kbd_buf) - 1, KBD_NORMAL, on_search_keyboard_done);
}

void ui_open_find_keyboard()
{
    snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%s", g_app.find_query.c_str());
    OpenKeyboard(tr("Find in article"), g_app.kbd_buf, (int)sizeof(g_app.kbd_buf) - 1, KBD_NORMAL, on_find_keyboard_done);
}

void ui_open_custom_lang_keyboard()
{
    snprintf(g_app.kbd_buf, sizeof(g_app.kbd_buf), "%s", g_app.settings.lang.c_str());
    OpenKeyboard(tr("Wikipedia language code (e.g. en, cs, de)"), g_app.kbd_buf, 16, KBD_NORMAL, on_custom_lang_keyboard_done);
}
