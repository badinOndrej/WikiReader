#include "app.h"
#include "i18n.h"
#include "image_loader.h"
#include "ui.h"
#include "utils.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>

AppContext g_app;

namespace
{
bool g_pointer_down = false;
int g_down_x = 0;
int g_down_y = 0;
bool g_suppress_next_up = false;

bool g_viewer_drag_armed = false;
bool g_viewer_dragging = false;
double g_drag_start_pan_x = 0.5;
double g_drag_start_pan_y = 0.5;
int g_drag_last_draw_x = 0;
int g_drag_last_draw_y = 0;
uint64_t g_drag_last_draw_ms = 0;

uint64_t monotonic_ms()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

ifont *open_ui_font(const char *primary, const char *fallback, int size)
{
    ifont *f = OpenFont(primary, size, 1);
    if (!f && fallback)
        f = OpenFont(fallback, size, 1);
    return f;
}

void build_sorted_langlinks()
{
    g_app.sorted_langlinks = g_app.parsed_article.langlinks;
    std::sort(g_app.sorted_langlinks.begin(), g_app.sorted_langlinks.end(),
              [](const WikiLangLink &a, const WikiLangLink &b) {
                  auto rank = [](const std::string &l) -> int {
                      if (l == "en") return 0;
                      if (l == "cs") return 1;
                      if (l == "sk") return 2;
                      if (l == "de") return 3;
                      if (l == "fr") return 4;
                      if (l == "es") return 5;
                      if (l == "pl") return 6;
                      return 100;
                  };
                  int ra = rank(a.lang);
                  int rb = rank(b.lang);
                  if (ra != rb) return ra < rb;
                  return a.lang < b.lang;
              });
}
#ifdef WIKI_SIMULATOR
void status_bar_timer_cb()
{
    ui_refresh_status_bar_if_changed();
    SetWeakTimer("wiki_status_tick", status_bar_timer_cb, 30000);
}
#endif

void gif_anim_timer_cb();

void compute_viewer_target_size(int &target_w, int &target_h, double &max_up)
{
    int cap_h = g_app.viewer_img_caption.empty() ? 0 : g_app.ui.sc(132);
    int pad = g_app.ui.sc(16);
    int area_w = std::max(120, g_app.width - 2 * pad);
    int area_h = std::max(120, g_app.height - g_app.ui.header_bottom() - cap_h - 2 * pad);
    target_w = g_app.viewer_zoomed ? (area_w * 2) : area_w;
    target_h = g_app.viewer_zoomed ? (area_h * 2) : area_h;
    max_up = g_app.viewer_zoomed ? 8.0 : 4.0;
}

void render_viewer_gif_current_frame(bool fast_scale)
{
    if (g_app.viewer_bmp)
    {
        free(g_app.viewer_bmp);
        g_app.viewer_bmp = NULL;
    }
    if (!g_app.viewer_gif.is_open()) return;
    int tw = 0, th = 0;
    double max_up = 4.0;
    compute_viewer_target_size(tw, th, max_up);
    g_app.viewer_bmp = g_app.viewer_gif.render_current(tw, th, g_app.settings.color_mode, max_up, fast_scale);
}

void schedule_gif_anim_timer()
{
    ClearTimer(gif_anim_timer_cb);
    if (g_app.state != STATE_IMAGE_VIEW || !g_app.viewer_gif_playing ||
        !g_app.viewer_gif.is_open() || g_app.viewer_gif.frame_count() <= 1)
        return;
    int delay = g_app.viewer_gif.current_delay_ms();
#ifdef WIKI_SIMULATOR
    if (delay < 50) delay = 50;
#else
    // Dynamic A2 waveform on PocketBook completes in ~100-125ms
    if (delay < 110) delay = 110;
#endif
    if (delay > 5000) delay = 5000;
    SetWeakTimer("wiki_gif_anim", gif_anim_timer_cb, delay);
}

void gif_anim_timer_cb()
{
    if (g_app.state != STATE_IMAGE_VIEW || !g_app.viewer_gif_playing ||
        !g_app.viewer_gif.is_open() || g_app.viewer_gif.frame_count() <= 1)
        return;
    if (g_app.viewer_gif.next_frame())
    {
        render_viewer_gif_current_frame(true);
        ui_refresh_image_viewer_frame(true);
    }
    schedule_gif_anim_timer();
}

inline int active_panel_flags(bool show_status_bar)
{
    return show_status_bar ? (PANEL_ENABLED | PANEL_NO_FB_OFFSET) : PANEL_DISABLED;
}

void refresh_active_find_matches()
{
    if (!g_app.find_active || g_app.find_query.empty())
        return;
    find_in_paginated_doc(g_app.paginated, g_app.reader_fonts, g_app.find_query, g_app.find_matches);
    if (g_app.find_matches.empty())
    {
        g_app.find_current_idx = -1;
        return;
    }
    int pick = 0;
    for (size_t i = 0; i < g_app.find_matches.size(); i++)
    {
        if (g_app.find_matches[i].page >= g_app.article_page)
        {
            pick = (int)i;
            break;
        }
    }
    g_app.find_current_idx = pick;
}
} // namespace

AppContext::AppContext()
    : width(0), height(0),
      font_title(NULL), font_bold(NULL), font_regular(NULL), font_small(NULL),
      state(STATE_HOME), return_state(STATE_HOME),
      home_tab(TAB_SAVED), home_page(0),
      discovery_loaded(false),
      has_article(false), article_page(0), article_saved(false),
      article_from_cache_only(false), partial_flip_count(0),
      citation_popup_open(false),
      find_active(false), find_current_idx(-1),
      dict_popup_open(false), dict_picker_open(false),
      dict_match_status(0), dict_def_page(0), dict_picker_page(0),
      toc_page(0), langs_page(0), goto_target_page(0), langs_for_article(false), langs_for_ui(false),
      viewer_bmp(NULL), viewer_gif_playing(true),
      viewer_src_w(0), viewer_src_h(0),
      viewer_zoomed(false), viewer_pan_x(0.5), viewer_pan_y(0.5)
{
    memset(kbd_buf, 0, sizeof(kbd_buf));
    dict_word_rect.x = 0;
    dict_word_rect.y = 0;
    dict_word_rect.w = 0;
    dict_word_rect.h = 0;
}

void UiMetrics::update(int screen_w, int screen_h, int device_dpi, bool show_status_bar)
{
    int short_side = std::min(screen_w, screen_h);
    dpi = (device_dpi >= 100 && device_dpi <= 600) ? device_dpi : 300;

    float dpi_scale = (device_dpi >= 100 && device_dpi <= 600)
                          ? ((float)device_dpi / 300.0f)
                          : ((float)short_side / 1072.0f);

    // Keep horizontal chrome comfortable on narrower screens (e.g. 758px wide)
    float width_cap = (float)short_side / 960.0f;
    if (width_cap < dpi_scale)
        dpi_scale = width_cap;

    if (dpi_scale < 0.65f) dpi_scale = 0.65f;
    if (dpi_scale > 1.35f) dpi_scale = 1.35f;

    scale           = dpi_scale;
#ifdef WIKI_SIMULATOR
    status_h        = show_status_bar ? sc(34) : 0;
#else
    status_h        = show_status_bar ? PanelHeight() : 0;
#endif
    header_h        = sc(80);
    search_h        = sc(80);
    tabs_h          = sc(66);
    footer_h        = sc(78);
    reader_top_h    = header_h;
    reader_bot_h    = footer_h;
    reader_margin_x = sc(36);
    reader_margin_y = sc(18);
    hdr_btn_h       = sc(52);
}

void refresh_home_lists()
{
    g_app.saved_list = storage_list_saved_articles();
    g_app.history_list = storage_list_history(100);
}

void handle_orientation_change(int new_orientation)
{
    if (IsInA2Update())
        ExitUpdateA2();
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
    SetOrientation(new_orientation);
    SetPanelType(active_panel_flags(g_app.settings.show_status_bar));

    int new_w = ScreenWidth();
    int new_h = ScreenHeight();
    if (new_w <= 0 || new_h <= 0)
        return;

    if (new_w == g_app.width && new_h == g_app.height)
    {
        g_app.ui.update(g_app.width, g_app.height, get_screen_dpi(), g_app.settings.show_status_bar);
        ui_draw_current_screen(true);
        return;
    }

    double progress = 0.0;
    if (g_app.has_article && g_app.paginated.pages.size() > 1)
        progress = (double)g_app.article_page / (double)(g_app.paginated.pages.size() - 1);

    g_app.width = new_w;
    g_app.height = new_h;
    g_app.ui.update(g_app.width, g_app.height, get_screen_dpi(), g_app.settings.show_status_bar);

    // Re-decode cached images for the new viewport aspect/width
    image_memcache_clear();
    if (g_app.state == STATE_IMAGE_VIEW)
        rebuild_image_viewer_bitmap();

    if (g_app.has_article)
    {
        int ax = g_app.ui.reader_margin_x;
        int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
        int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
        int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
        if (aw < 160) aw = 160;
        if (ah < 160) ah = 160;

        paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                         g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale,
                         g_app.expanded_groups, g_app.paginated);

        int max_p = (int)g_app.paginated.pages.size() - 1;
        if (max_p < 0) max_p = 0;
        g_app.article_page = (int)(progress * max_p + 0.5);
        if (g_app.article_page < 0) g_app.article_page = 0;
        if (g_app.article_page > max_p) g_app.article_page = max_p;

        storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
        refresh_active_find_matches();
    }

    // Clamp overlay/home list page indices safely in ui_draw_current_screen
    g_app.partial_flip_count = 0;
    ui_draw_current_screen(true);
}

void toggle_collapsible_group(int group_id)
{
    if (!g_app.has_article || group_id <= 0) return;
    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;

    if (g_app.expanded_groups.count(group_id))
        g_app.expanded_groups.erase(group_id);
    else
        g_app.expanded_groups.insert(group_id);

    int prev_page = g_app.article_page;

    int ax = g_app.ui.reader_margin_x;
    int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
    int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
    int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
    if (aw < 160) aw = 160;
    if (ah < 160) ah = 160;

    paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                     g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale,
                     g_app.expanded_groups, g_app.paginated);

    int max_p = (int)g_app.paginated.pages.size() - 1;
    if (max_p < 0) max_p = 0;
    g_app.article_page = std::min(prev_page, max_p);
    if (g_app.article_page < 0) g_app.article_page = 0;
    refresh_active_find_matches();
    ui_draw_current_screen(true);
}

void reload_reader_fonts_and_repaginate()
{
    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
    double progress = 0.0;
    if (g_app.has_article && g_app.paginated.pages.size() > 1)
        progress = (double)g_app.article_page / (double)(g_app.paginated.pages.size() - 1);

    SetPanelType(active_panel_flags(g_app.settings.show_status_bar));
    g_app.width = ScreenWidth();
    g_app.height = ScreenHeight();
    g_app.ui.update(g_app.width, g_app.height, get_screen_dpi(), g_app.settings.show_status_bar);
    open_reader_fonts(g_app.reader_fonts, g_app.settings.font_size_idx, g_app.settings.use_serif, g_app.ui.scale);

    if (g_app.has_article)
    {
        int ax = g_app.ui.reader_margin_x;
        int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
        int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
        int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
        if (aw < 160) aw = 160;
        if (ah < 160) ah = 160;

        paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                         g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale,
                         g_app.expanded_groups, g_app.paginated);

        int max_p = (int)g_app.paginated.pages.size() - 1;
        if (max_p < 0) max_p = 0;
        g_app.article_page = (int)(progress * max_p + 0.5);
        if (g_app.article_page < 0) g_app.article_page = 0;
        if (g_app.article_page > max_p) g_app.article_page = max_p;
        refresh_active_find_matches();
    }
}

void reparse_and_repaginate_current_article()
{
    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
    if (!g_app.has_article) return;
    g_app.expanded_groups.clear();
    parse_wikipedia_article(g_app.raw_article, g_app.parsed_article, g_app.settings.ref_mode);
    reload_reader_fonts_and_repaginate();
}

void open_article(const std::string &lang, const std::string &title,
                  bool push_back_stack, bool force_refresh,
                  const std::string &target_anchor, int preferred_page)
{
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);
    if (nt.empty()) return;

    // Save reading progress of the currently open article first
    if (g_app.has_article)
    {
        storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
    }

    WikiArticleRaw raw;
    bool is_saved = false;
    int saved_page = 0;
    bool loaded_from_cache = false;

    if (!force_refresh)
    {
        if (storage_get_article(lc, nt, raw, &is_saved, &saved_page))
            loaded_from_cache = true;
    }

    if (!loaded_from_cache)
    {
        ui_show_status_banner("Loading \"" + nt + "\" (" + to_upper_ascii(lc) + ")...");
        std::string err;
        if (!wiki_fetch_article(lc, nt, raw, &err))
        {
            // Fallback to cached copy if force_refresh failed offline
            if (force_refresh && storage_get_article(lc, nt, raw, &is_saved, &saved_page))
            {
                loaded_from_cache = true;
                Message(ICON_WARNING, tr("Offline"), tr("Could not refresh from Wikipedia. Showing cached version."), 2200);
            }
            else
            {
                ui_draw_current_screen(true);
                Message(ICON_ERROR, tr("Could not load article"),
                        err.empty() ? tr("Could not load article") : err.c_str(), 3000);
                return;
            }
        }
        else
        {
            storage_put_article(raw, false);
            is_saved = storage_is_article_saved(raw.lang, raw.title);
        }
    }

    // Push previous article onto Back stack if requested
    if (push_back_stack && g_app.has_article && g_app.state == STATE_ARTICLE)
    {
        NavEntry prev;
        prev.lang = g_app.raw_article.lang;
        prev.title = g_app.raw_article.title;
        prev.page = g_app.article_page;
        g_app.back_stack.push_back(prev);
        if (g_app.back_stack.size() > 64)
            g_app.back_stack.erase(g_app.back_stack.begin());
        g_app.forward_stack.clear();
    }

    image_memcache_clear();
    g_app.expanded_groups.clear();
    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
    g_app.find_active = false;
    g_app.find_matches.clear();
    g_app.find_current_idx = -1;

    g_app.raw_article = raw;
    g_app.article_saved = is_saved;
    g_app.article_from_cache_only = loaded_from_cache;
    g_app.has_article = true;

    parse_wikipedia_article(g_app.raw_article, g_app.parsed_article, g_app.settings.ref_mode);
    build_sorted_langlinks();

    int ax = g_app.ui.reader_margin_x;
    int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
    int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
    int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
    if (aw < 160) aw = 160;
    if (ah < 160) ah = 160;

    paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                     g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale,
                     g_app.expanded_groups, g_app.paginated);

    int max_p = (int)g_app.paginated.pages.size() - 1;
    if (max_p < 0) max_p = 0;

    int page_idx = 0;
    if (!target_anchor.empty())
    {
        std::map<std::string, int>::const_iterator it = g_app.paginated.anchor_to_page.find(target_anchor);
        if (it != g_app.paginated.anchor_to_page.end())
            page_idx = it->second;
    }
    else if (preferred_page >= 0)
    {
        page_idx = preferred_page;
    }
    else if (loaded_from_cache && saved_page > 0)
    {
        page_idx = saved_page;
    }

    if (page_idx < 0) page_idx = 0;
    if (page_idx > max_p) page_idx = max_p;

    g_app.article_page = page_idx;
    g_app.partial_flip_count = 0;
    g_app.state = STATE_ARTICLE;

    // If this article is saved offline and was freshly refreshed, keep its pinned image list in sync
    if (g_app.article_saved && force_refresh)
    {
        std::vector<std::string> urls;
        std::set<std::string> seen;
        for (size_t i = 0; i < g_app.parsed_article.blocks.size(); i++)
        {
            const DocBlock &b = g_app.parsed_article.blocks[i];
            if (b.type == BLOCK_IMAGE && !b.image_url.empty() && !seen.count(b.image_url))
            {
                seen.insert(b.image_url);
                urls.push_back(b.image_url);
            }
        }
        storage_set_saved_article_images(raw.lang, raw.title, urls);
    }

    storage_add_history(raw.lang, raw.title, raw.display_title);
    refresh_home_lists();

    ui_draw_current_screen(true);
}

void toggle_save_current_article()
{
    if (!g_app.has_article) return;

    g_app.article_saved = !g_app.article_saved;
    storage_set_article_saved(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_saved);

    if (!g_app.article_saved)
    {
        refresh_home_lists();
        ui_draw_current_screen(false);
        Message(ICON_INFORMATION, tr("Removed from Saved"), tr("Article unmarked from Saved list."), 1600);
        return;
    }

    // Collect unique inline image URLs belonging to this article
    std::vector<std::string> urls;
    std::set<std::string> seen;
    for (size_t i = 0; i < g_app.parsed_article.blocks.size(); i++)
    {
        const DocBlock &b = g_app.parsed_article.blocks[i];
        if (b.type == BLOCK_IMAGE && !b.image_url.empty() && !seen.count(b.image_url))
        {
            seen.insert(b.image_url);
            urls.push_back(b.image_url);
        }
    }

    // Pin these image URLs so cache pruning / Clear Cache never deletes them
    storage_set_saved_article_images(g_app.raw_article.lang, g_app.raw_article.title, urls);

    // Prefetch uncached images when inline images are enabled and network is already connected
    int already_cached = 0;
    std::vector<std::string> missing;
    for (size_t i = 0; i < urls.size(); i++)
    {
        if (storage_has_cached_image(urls[i]))
            already_cached++;
        else
            missing.push_back(urls[i]);
    }

    const int MAX_PREFETCH_IMAGES = 40;
    int fetched = 0;
    int target = std::min((int)missing.size(), MAX_PREFETCH_IMAGES);

    iv_netinfo *ni = NetInfo();
    bool online = (ni && ni->connected != 0);

    if (g_app.settings.show_images && target > 0 && online)
    {
        for (int i = 0; i < target; i++)
        {
            char msg[96];
            snprintf(msg, sizeof(msg), "Saving offline: image %d / %d...", i + 1, target);
            ui_show_status_banner(msg);

            std::vector<uint8_t> bytes;
            std::string err;
            if (wiki_fetch_binary(missing[(size_t)i], bytes, &err) && !bytes.empty())
            {
                storage_put_cached_image(missing[(size_t)i], bytes);
                fetched++;
            }
        }
    }

    refresh_home_lists();
    ui_draw_current_screen(true);

    char done_msg[128];
    int total_cached = already_cached + fetched;
    if (!g_app.settings.show_images || urls.empty())
    {
        snprintf(done_msg, sizeof(done_msg), "%s", tr("Article saved for offline reading."));
    }
    else if (!online && target > 0)
    {
        snprintf(done_msg, sizeof(done_msg), "Saved offline (text + %d/%d cached images; connect Wi-Fi to fetch more).",
                 total_cached, (int)urls.size());
    }
    else
    {
        snprintf(done_msg, sizeof(done_msg), "Saved offline with %d / %d images cached.",
                 total_cached, (int)urls.size());
    }
    Message(ICON_INFORMATION, tr("Saved offline"), done_msg, 2000);
}

void perform_search(const std::string &query)
{
    std::string q = trim_whitespace(query);
    if (q.empty())
        return;

    g_app.last_search_query = q;
    ui_show_status_banner("Searching \"" + q + "\" (" + to_upper_ascii(g_app.settings.lang) + ")...");

    WikiSearchResponse resp;
    std::string err;
    if (!wiki_search(g_app.settings.lang, q, resp, &err))
    {
        g_app.state = STATE_HOME;
        ui_draw_current_screen(true);
        Message(ICON_ERROR, tr("Search failed"),
                err.empty() ? tr("Search failed") : err.c_str(), 3000);
        return;
    }

    g_app.search_lang = g_app.settings.lang;
    g_app.search_results.swap(resp.results);
    g_app.search_suggestion = resp.suggestion;
    g_app.search_exact_title = resp.exact_title;
    g_app.home_tab = TAB_SEARCH;
    g_app.home_page = 0;
    g_app.state = STATE_HOME;
    ui_draw_current_screen(true);

    if (g_app.search_results.empty() &&
        g_app.search_suggestion.empty() &&
        g_app.search_exact_title.empty())
    {
        Message(ICON_INFORMATION, tr("No results"), tr("No Wikipedia articles matched your query."), 2200);
    }
}

void start_find_in_article(const std::string &query)
{
    std::string q = trim_whitespace(query);
    if (!g_app.has_article || q.empty())
    {
        ui_draw_current_screen(true);
        return;
    }

    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
    g_app.find_active = true;
    g_app.find_query = q;
    find_in_paginated_doc(g_app.paginated, g_app.reader_fonts, q, g_app.find_matches);

    if (g_app.find_matches.empty())
    {
        g_app.find_current_idx = -1;
        ui_draw_current_screen(true);
        Message(ICON_INFORMATION, tr("Find in article"), tr("No matches found in this article."), 1800);
        return;
    }

    // Jump to the first match on or after the current page (wrapping to match 0)
    int pick = 0;
    for (size_t i = 0; i < g_app.find_matches.size(); i++)
    {
        if (g_app.find_matches[i].page >= g_app.article_page)
        {
            pick = (int)i;
            break;
        }
    }
    g_app.find_current_idx = pick;
    g_app.article_page = g_app.find_matches[(size_t)pick].page;
    storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
    ui_draw_current_screen(true);
}

void step_find_in_article(int delta)
{
    if (!g_app.find_active || g_app.find_matches.empty()) return;
    g_app.citation_popup_open = false;
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;

    int n = (int)g_app.find_matches.size();
    int cur = g_app.find_current_idx;
    if (cur < 0 || cur >= n) cur = 0;
    int nxt = ((cur + delta) % n + n) % n;

    int prev_page = g_app.article_page;
    g_app.find_current_idx = nxt;
    g_app.article_page = g_app.find_matches[(size_t)nxt].page;
    storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);

    bool full = (g_app.article_page != prev_page);
    if (!full)
        full = should_full_refresh_on_flip();
    ui_draw_current_screen(full);
}

void clear_find_in_article()
{
    g_app.find_active = false;
    g_app.find_matches.clear();
    g_app.find_current_idx = -1;
}

namespace
{
std::string format_dictionary_translation(const std::string &raw)
{
    if (raw.empty()) return "";
    // Convert common PocketBook dictionary HTML line-break / block tags into newlines
    std::string s;
    s.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); )
    {
        if (raw[i] == '<')
        {
            size_t end = raw.find('>', i + 1);
            if (end == std::string::npos)
                break;
            std::string tag = to_lower_ascii(trim_whitespace(raw.substr(i + 1, end - i - 1)));
            // Strip attributes from tag name
            size_t sp = tag.find_first_of(" \t\r\n/");
            std::string name = (tag.size() > 0 && tag[0] == '/')
                                   ? tag.substr(0, tag.find_first_of(" \t\r\n", 1))
                                   : tag.substr(0, sp);
            if (name == "br" || name == "/p" || name == "/div" || name == "/li" ||
                name == "/tr" || name == "/dtrn" || name == "/ex" || name == "/k")
            {
                if (!s.empty() && s.back() != '\n')
                    s.push_back('\n');
            }
            else if (name == "li")
            {
                if (!s.empty() && s.back() != '\n')
                    s.push_back('\n');
                s += "• ";
            }
            i = end + 1;
        }
        else
        {
            s.push_back(raw[i]);
            i++;
        }
    }

    s = decode_html_entities(s);

    // Clean each line and collapse >2 consecutive blank lines
    std::string out;
    out.reserve(s.size());
    size_t pos = 0;
    int empty_run = 0;
    while (pos <= s.size())
    {
        size_t nl = s.find('\n', pos);
        std::string line = (nl == std::string::npos) ? s.substr(pos) : s.substr(pos, nl - pos);
        line = collapse_whitespace(line);
        if (line.empty())
        {
            if (!out.empty() && empty_run == 0)
            {
                out.push_back('\n');
                empty_run++;
            }
        }
        else
        {
            if (!out.empty())
                out.push_back('\n');
            out += line;
            empty_run = 0;
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return trim_whitespace(out);
}

std::string pick_best_dictionary(const std::vector<std::string> &dicts,
                                 const std::string &preferred,
                                 const std::string &article_lang)
{
    if (dicts.empty()) return "";
    if (!preferred.empty())
    {
        for (size_t i = 0; i < dicts.size(); i++)
            if (dicts[i] == preferred)
                return dicts[i];
    }

    std::string lc = to_lower_ascii(article_lang);
    auto match_hint = [&](const std::string &name) -> bool {
        std::string low = to_lower_ascii(name);
        if (lc == "en") return (low.find("en") != std::string::npos || low.find("english") != std::string::npos ||
                                low.find("webster") != std::string::npos || low.find("oxford") != std::string::npos);
        if (lc == "cs") return (low.find("cs") != std::string::npos || low.find("cz") != std::string::npos ||
                                low.find("czech") != std::string::npos);
        if (lc == "de") return (low.find("de") != std::string::npos || low.find("german") != std::string::npos ||
                                low.find("deutsch") != std::string::npos);
        if (lc == "fr") return (low.find("fr") != std::string::npos || low.find("french") != std::string::npos);
        if (lc == "es") return (low.find("es") != std::string::npos || low.find("spanish") != std::string::npos);
        if (lc == "pl") return (low.find("pl") != std::string::npos || low.find("polish") != std::string::npos);
        if (lc == "sk") return (low.find("sk") != std::string::npos || low.find("slovak") != std::string::npos);
        if (lc == "uk") return (low.find("uk") != std::string::npos || low.find("ukrain") != std::string::npos);
        if (lc == "it") return (low.find("it") != std::string::npos || low.find("italian") != std::string::npos);
        return !lc.empty() && low.find(lc) != std::string::npos;
    };

    for (size_t i = 0; i < dicts.size(); i++)
        if (match_hint(dicts[i]))
            return dicts[i];

    return dicts[0];
}

void run_dictionary_lookup_current()
{
    g_app.dict_headword = g_app.dict_query_word;
    g_app.dict_definition.clear();
    g_app.dict_match_status = LOOKUP_WORD_NOT_FOUND;
    g_app.dict_def_page = 0;

    if (g_app.dict_active_name.empty())
    {
        g_app.dict_definition = tr("No PocketBook dictionaries are installed on this device.\nYou can still search this word on Wikipedia below.");
        return;
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    const char *opened = DictionaryOpened();
    if (!opened || g_app.dict_active_name != opened)
    {
        if (!OpenDictionary(g_app.dict_active_name.c_str()))
        {
            g_app.dict_definition = "Could not open dictionary \"" + g_app.dict_active_name + "\".";
            return;
        }
    }

    char *w_out = NULL;
    char *t_out = NULL;
    int res = LookupWord(g_app.dict_query_word.c_str(), &w_out, &t_out);

    // If not an exact match and ASCII uppercase letters exist, also try lowercased query
    std::string low_q = to_lower_ascii(g_app.dict_query_word);
    if (res != LOOKUP_WORD_FOUND_EXACT && low_q != g_app.dict_query_word)
    {
        char *w2 = NULL;
        char *t2 = NULL;
        int res2 = LookupWord(low_q.c_str(), &w2, &t2);
        if (res2 > res)
        {
            res = res2;
            w_out = w2;
            t_out = t2;
        }
        else if (res != LOOKUP_WORD_NOT_FOUND)
        {
            // Restore original cursor if original match was better
            LookupWord(g_app.dict_query_word.c_str(), &w_out, &t_out);
        }
    }
#pragma GCC diagnostic pop

    g_app.dict_match_status = res;
    if (res != LOOKUP_WORD_NOT_FOUND && t_out && t_out[0])
    {
        if (w_out && w_out[0])
            g_app.dict_headword = w_out;
        g_app.dict_definition = format_dictionary_translation(t_out);
        if (g_app.dict_definition.empty())
            g_app.dict_definition = trim_whitespace(t_out);
    }
    else
    {
        g_app.dict_definition = "No definition found for \"" + g_app.dict_query_word +
                                "\" in " + g_app.dict_active_name + ".";
    }
}
} // namespace

void open_dictionary_for_word(const std::string &word, const FindHighlightRect &rect)
{
    std::string w = trim_whitespace(word);
    if (w.empty()) return;

    g_app.citation_popup_open = false;
    g_app.dict_popup_open = true;
    g_app.dict_picker_open = false;
    g_app.dict_picker_page = 0;
    g_app.dict_query_word = w;
    g_app.dict_word_rect = rect;

    g_app.dict_available.clear();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    char **list = EnumDictionaries();
#pragma GCC diagnostic pop
    if (list)
    {
        for (int i = 0; list[i] != NULL; i++)
        {
            if (list[i][0])
                g_app.dict_available.push_back(list[i]);
        }
    }

    g_app.dict_active_name = pick_best_dictionary(
        g_app.dict_available, g_app.settings.dict_name, g_app.raw_article.lang);

    run_dictionary_lookup_current();
    ui_draw_current_screen(false);
}

void dict_step_entry(int delta)
{
    if (!g_app.dict_popup_open || g_app.dict_active_name.empty()) return;
    char *w_out = NULL;
    char *t_out = NULL;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    int res = (delta < 0) ? LookupPrevious(&w_out, &t_out) : LookupNext(&w_out, &t_out);
#pragma GCC diagnostic pop
    if (res != LOOKUP_WORD_NOT_FOUND && t_out && t_out[0])
    {
        g_app.dict_match_status = res;
        if (w_out && w_out[0])
            g_app.dict_headword = w_out;
        g_app.dict_definition = format_dictionary_translation(t_out);
        if (g_app.dict_definition.empty())
            g_app.dict_definition = trim_whitespace(t_out);
        g_app.dict_def_page = 0;
        ui_draw_current_screen(false);
    }
}

void dict_select_dictionary(const std::string &name)
{
    if (name.empty()) return;
    g_app.dict_active_name = name;
    g_app.settings.dict_name = name;
    storage_save_settings(g_app.settings);
    g_app.dict_picker_open = false;
    run_dictionary_lookup_current();
    ui_draw_current_screen(false);
}

void close_dictionary_popup()
{
    g_app.dict_popup_open = false;
    g_app.dict_picker_open = false;
}

bool should_full_refresh_on_flip()
{
    g_app.partial_flip_count++;
    int n = g_app.settings.full_refresh_every;
    if (n <= 0) return false;
    if (n == 1) return true;
    return (g_app.partial_flip_count % n == 0);
}

void open_random_article()
{
    ui_show_status_banner("Picking a random article (" + to_upper_ascii(g_app.settings.lang) + ")...");
    std::string title;
    std::string err;
    if (!wiki_random_title(g_app.settings.lang, title, &err))
    {
        ui_draw_current_screen(true);
        Message(ICON_ERROR, tr("Random article failed"),
                err.empty() ? tr("Random article failed") : err.c_str(), 3000);
        return;
    }
    open_article(g_app.settings.lang, title, true, false);
}

void discovery_startup_timer_cb()
{
    if (g_app.state == STATE_HOME && g_app.settings.show_discovery)
        load_discovery_feed_if_needed(false, true);
}

void load_discovery_feed_if_needed(bool force_refresh, bool redraw_if_changed)
{
    if (!g_app.settings.show_discovery)
    {
        g_app.discovery_loaded = false;
        g_app.discovery_feed = WikiDiscoveryFeed();
        return;
    }

    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char date_key[32];
    snprintf(date_key, sizeof(date_key), "%04d-%02d-%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);

    std::string lc = sanitize_lang_code(g_app.settings.lang);
    if (!force_refresh && g_app.discovery_loaded &&
        g_app.discovery_feed.lang == lc && g_app.discovery_feed.date_key == date_key)
    {
        return;
    }

    // 1. Try today's cached feed from SQLite first (instant & works offline)
    if (!force_refresh)
    {
        std::string cached_json;
        if (storage_get_discovery_cache(lc, date_key, cached_json))
        {
            WikiDiscoveryFeed parsed;
            if (parse_wiki_discovery_json(lc, date_key, cached_json, parsed))
            {
                g_app.discovery_feed = parsed;
                g_app.discovery_loaded = true;
                if (redraw_if_changed && g_app.state == STATE_HOME)
                    ui_draw_current_screen(false);
                return;
            }
        }
    }

    // 2. Fetch live only if already online (unless user explicitly tapped Refresh / Load)
    if (force_refresh)
        ui_show_status_banner("Loading today's Wikipedia feed (" + to_upper_ascii(lc) + ")...");

    WikiDiscoveryFeed feed;
    std::string raw_json;
    std::string err;
    if (wiki_fetch_discovery_feed(lc, feed, &raw_json, force_refresh, &err))
    {
        storage_put_discovery_cache(lc, date_key, raw_json);
        g_app.discovery_feed = feed;
        g_app.discovery_loaded = true;
        if (redraw_if_changed && g_app.state == STATE_HOME)
            ui_draw_current_screen(true);
    }
    else
    {
        if (g_app.discovery_feed.lang != lc)
        {
            g_app.discovery_loaded = false;
            g_app.discovery_feed = WikiDiscoveryFeed();
        }
        if (force_refresh)
        {
            if (g_app.state == STATE_HOME)
                ui_draw_current_screen(true);
            Message(ICON_INFORMATION, tr("Discovery feed unavailable"),
                    err.empty() ? tr("Discovery feed unavailable") : err.c_str(), 2200);
        }
    }
}

void init_app()
{
    wiki_api_init();
    storage_init(APP_DATA_DIR, DB_PATH);
    storage_load_settings(g_app.settings);
    i18n_set_lang(g_app.settings.ui_lang);

    SetPanelType(active_panel_flags(g_app.settings.show_status_bar));

    g_app.width = ScreenWidth();
    g_app.height = ScreenHeight();
    g_app.ui.update(g_app.width, g_app.height, get_screen_dpi(), g_app.settings.show_status_bar);

    g_app.font_title   = open_ui_font("LiberationSans-Bold", "LiberationSans", std::max(16, g_app.ui.sc(30)));
    g_app.font_bold    = open_ui_font("LiberationSans-Bold", "LiberationSans", std::max(14, g_app.ui.sc(23)));
    g_app.font_regular = open_ui_font("LiberationSans", "LiberationSans-Regular", std::max(13, g_app.ui.sc(22)));
    g_app.font_small   = open_ui_font("LiberationSans", "LiberationSans-Regular", std::max(12, g_app.ui.sc(18)));

    open_reader_fonts(g_app.reader_fonts, g_app.settings.font_size_idx, g_app.settings.use_serif, g_app.ui.scale);

    // Hydrate today's discovery feed from SQLite cache synchronously (0 ms, no network)
    if (g_app.settings.show_discovery)
    {
        time_t now = time(NULL);
        struct tm tmv;
        localtime_r(&now, &tmv);
        char dk[32];
        snprintf(dk, sizeof(dk), "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
        std::string cached_json;
        if (storage_get_discovery_cache(g_app.settings.lang, dk, cached_json))
        {
            WikiDiscoveryFeed parsed;
            if (parse_wiki_discovery_json(g_app.settings.lang, dk, cached_json, parsed))
            {
                g_app.discovery_feed = parsed;
                g_app.discovery_loaded = true;
            }
        }
    }

    refresh_home_lists();
    g_app.home_tab = g_app.saved_list.empty() ? TAB_SEARCH : TAB_SAVED;
    g_app.state = STATE_HOME;

    ui_draw_current_screen(true);
    if (g_app.settings.show_discovery && !g_app.discovery_loaded)
        SetWeakTimer("wiki_discovery_init", discovery_startup_timer_cb, 150);
#ifdef WIKI_SIMULATOR
    SetWeakTimer("wiki_status_tick", status_bar_timer_cb, 30000);
#endif
}

void close_image_viewer()
{
    ClearTimer(gif_anim_timer_cb);
    if (IsInA2Update())
        ExitUpdateA2();
    g_app.viewer_gif.close();
    if (g_app.viewer_bmp)
    {
        free(g_app.viewer_bmp);
        g_app.viewer_bmp = NULL;
    }
    g_app.viewer_img_bytes.clear();
    g_app.viewer_img_url.clear();
    g_app.viewer_img_caption.clear();
    g_app.viewer_gif_playing = true;
    g_app.viewer_src_w = 0;
    g_app.viewer_src_h = 0;
    g_app.viewer_zoomed = false;
    g_app.viewer_pan_x = 0.5;
    g_app.viewer_pan_y = 0.5;
}

void rebuild_image_viewer_bitmap()
{
    if (IsInA2Update())
        ExitUpdateA2();
    if (g_app.viewer_bmp)
    {
        free(g_app.viewer_bmp);
        g_app.viewer_bmp = NULL;
    }
    if (g_app.viewer_img_bytes.empty()) return;

    // Fast path: if streaming GIF player is already open (e.g. zoom / rotation), just re-scale active frame!
    if (g_app.viewer_gif.is_open())
    {
        render_viewer_gif_current_frame(false);
        if (g_app.state == STATE_IMAGE_VIEW && g_app.viewer_gif_playing && g_app.viewer_gif.frame_count() > 1)
            schedule_gif_anim_timer();
        return;
    }

    if (is_gif_image(g_app.viewer_img_bytes) && g_app.viewer_gif.open(g_app.viewer_img_bytes))
    {
        g_app.viewer_src_w = g_app.viewer_gif.width();
        g_app.viewer_src_h = g_app.viewer_gif.height();
        render_viewer_gif_current_frame(false);
        if (g_app.state == STATE_IMAGE_VIEW && g_app.viewer_gif_playing && g_app.viewer_gif.frame_count() > 1)
            schedule_gif_anim_timer();
        return;
    }

    int target_w = 0, target_h = 0;
    double max_up = 4.0;
    compute_viewer_target_size(target_w, target_h, max_up);

    g_app.viewer_bmp = decode_and_scale_image(g_app.viewer_img_bytes, target_w, target_h,
                                              g_app.settings.color_mode, max_up,
                                              &g_app.viewer_src_w, &g_app.viewer_src_h);
}

void viewer_gif_toggle_play()
{
    if (!g_app.viewer_gif.is_open() || g_app.viewer_gif.frame_count() <= 1) return;
    g_app.viewer_gif_playing = !g_app.viewer_gif_playing;
    if (g_app.viewer_gif_playing)
    {
        ui_draw_current_screen(false);
        schedule_gif_anim_timer();
    }
    else
    {
        ClearTimer(gif_anim_timer_cb);
        if (IsInA2Update())
            ExitUpdateA2();
        // Re-render paused frame at full high quality and restore crisp full-color/gray display
        render_viewer_gif_current_frame(false);
        ui_draw_current_screen(true);
    }
}

void viewer_gif_step(int delta)
{
    if (!g_app.viewer_gif.is_open() || g_app.viewer_gif.frame_count() <= 1) return;
    g_app.viewer_gif_playing = false;
    ClearTimer(gif_anim_timer_cb);
    bool was_a2 = (IsInA2Update() != 0);
    if (was_a2)
        ExitUpdateA2();
    int n = g_app.viewer_gif.frame_count();
    int tgt = ((g_app.viewer_gif.current_frame() + delta) % n + n) % n;
    if (g_app.viewer_gif.seek_frame(tgt))
    {
        render_viewer_gif_current_frame(false);
        if (was_a2)
            ui_draw_current_screen(true);
        else
            ui_refresh_image_viewer_frame(false);
    }
}

void open_image_viewer(const std::string &url, const std::string &caption)
{
    if (url.empty()) return;
    close_image_viewer();

    g_app.viewer_img_url = url;
    g_app.viewer_img_caption = caption;
    g_app.viewer_gif_playing = true;
    g_app.viewer_zoomed = false;
    g_app.viewer_pan_x = 0.5;
    g_app.viewer_pan_y = 0.5;

    std::string hires_cache_key = "hires:" + url;
    bool have_bytes = false;
    bool url_mentions_gif = (to_lower_ascii(url).find(".gif") != std::string::npos);

    if (storage_get_cached_image(hires_cache_key, g_app.viewer_img_bytes) && !g_app.viewer_img_bytes.empty())
    {
        have_bytes = true;
    }

    iv_netinfo *ni = NetInfo();
    bool online = (ni && ni->connected != 0);

    // If URL is a .gif but cached hires bytes were a static .png thumbnail from before GIF support, try fetching the original .gif
    if (have_bytes && url_mentions_gif && !is_gif_image(g_app.viewer_img_bytes) && online)
    {
        have_bytes = false;
        g_app.viewer_img_bytes.clear();
    }

    if (!have_bytes && online)
    {
        std::vector<std::string> candidates = wiki_hires_image_candidates(url);
        if (!candidates.empty())
        {
            ui_show_status_banner(tr("Loading high-resolution image..."));
            for (size_t i = 0; i < candidates.size(); i++)
            {
                std::vector<uint8_t> bytes;
                if (storage_get_cached_image(candidates[i], bytes) && !bytes.empty())
                {
                    g_app.viewer_img_bytes.swap(bytes);
                    storage_put_cached_image(hires_cache_key, g_app.viewer_img_bytes);
                    have_bytes = true;
                    break;
                }
                std::string err;
                if (wiki_fetch_binary(candidates[i], bytes, &err) && !bytes.empty())
                {
                    // Verify it actually decodes (not an HTML error page)
                    ibitmap *probe = decode_and_scale_image(bytes, 32, 32, true, 1.0);
                    if (probe)
                    {
                        free(probe);
                        g_app.viewer_img_bytes.swap(bytes);
                        storage_put_cached_image(hires_cache_key, g_app.viewer_img_bytes);
                        have_bytes = true;
                        break;
                    }
                }
            }
        }
    }

    if (!have_bytes)
    {
        if (storage_get_cached_image(url, g_app.viewer_img_bytes) && !g_app.viewer_img_bytes.empty())
            have_bytes = true;
    }

    if (!have_bytes && online)
    {
        ui_show_status_banner(tr("Loading image..."));
        std::string err;
        if (wiki_fetch_binary(url, g_app.viewer_img_bytes, &err) && !g_app.viewer_img_bytes.empty())
        {
            storage_put_cached_image(url, g_app.viewer_img_bytes);
            have_bytes = true;
        }
    }

    if (!have_bytes)
    {
        close_image_viewer();
        ui_draw_current_screen(true);
        Message(ICON_WARNING, tr("Image unavailable"), tr("This image is not cached offline."), 2000);
        return;
    }

    g_app.state = STATE_IMAGE_VIEW;
    rebuild_image_viewer_bitmap();
    if (!g_app.viewer_bmp)
    {
        g_app.state = STATE_ARTICLE;
        close_image_viewer();
        ui_draw_current_screen(true);
        Message(ICON_ERROR, tr("Image error"), tr("Could not decode image."), 2000);
        return;
    }

    ui_draw_current_screen(true);
}

void shutdown_app()
{
    ClearTimer(discovery_startup_timer_cb);
#ifdef WIKI_SIMULATOR
    ClearTimer(status_bar_timer_cb);
#endif
    close_image_viewer();
    if (g_app.has_article)
    {
        storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
    }
    image_memcache_clear();
    close_reader_fonts(g_app.reader_fonts);
    if (g_app.font_title) CloseFont(g_app.font_title);
    if (g_app.font_bold) CloseFont(g_app.font_bold);
    if (g_app.font_regular) CloseFont(g_app.font_regular);
    if (g_app.font_small) CloseFont(g_app.font_small);
    storage_close();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    CloseDictionary();
#pragma GCC diagnostic pop
    wiki_api_cleanup();
}

int main_handler(int event_type, int param_one, int param_two)
{
    switch (event_type)
    {
    case EVT_INIT:
        init_app();
        break;

    case EVT_POINTERDOWN:
        g_pointer_down = true;
        g_down_x = param_one;
        g_down_y = param_two;
        g_suppress_next_up = false;
        g_viewer_dragging = false;
        g_viewer_drag_armed = (g_app.state == STATE_IMAGE_VIEW &&
                               g_app.viewer_zoomed &&
                               param_two >= g_app.ui.header_bottom());
        if (g_viewer_drag_armed)
        {
            g_drag_start_pan_x = g_app.viewer_pan_x;
            g_drag_start_pan_y = g_app.viewer_pan_y;
            g_drag_last_draw_x = param_one;
            g_drag_last_draw_y = param_two;
            g_drag_last_draw_ms = 0;
        }
        break;

    case EVT_POINTERMOVE:
#ifdef EVT_POINTERDRAG
    case EVT_POINTERDRAG:
#endif
        if (g_pointer_down && g_viewer_drag_armed &&
            g_app.state == STATE_IMAGE_VIEW && g_app.viewer_zoomed)
        {
            int dx = param_one - g_down_x;
            int dy = param_two - g_down_y;
            int deadzone = g_app.ui.sc(12);
            if (!g_viewer_dragging && (abs(dx) >= deadzone || abs(dy) >= deadzone))
                g_viewer_dragging = true;

            if (g_viewer_dragging)
            {
                if (ui_apply_image_viewer_drag(g_drag_start_pan_x, g_drag_start_pan_y, dx, dy))
                {
                    uint64_t now = monotonic_ms();
                    int step_px = g_app.ui.sc(10);
                    int moved_since_draw = abs(param_one - g_drag_last_draw_x) + abs(param_two - g_drag_last_draw_y);
                    uint64_t min_interval =
#ifdef WIKI_SIMULATOR
                        24ULL;
#else
                        95ULL;
#endif
                    if (g_drag_last_draw_ms == 0 ||
                        (moved_since_draw >= step_px && now - g_drag_last_draw_ms >= min_interval))
                    {
                        g_drag_last_draw_x = param_one;
                        g_drag_last_draw_y = param_two;
                        g_drag_last_draw_ms = now;
                        ui_refresh_image_viewer_frame(true);
                    }
                }
            }
        }
        break;

    case EVT_POINTERLONG:
        if (g_viewer_dragging)
            break;
        g_suppress_next_up = true;
        ui_handle_long_press(param_one, param_two);
        break;

#ifdef EVT_POINTERCANCEL
    case EVT_POINTERCANCEL:
        if (g_viewer_dragging)
        {
            g_viewer_dragging = false;
            g_viewer_drag_armed = false;
            g_pointer_down = false;
            bool playing_gif = (g_app.viewer_gif.is_open() &&
                                g_app.viewer_gif.frame_count() > 1 &&
                                g_app.viewer_gif_playing);
            if (!playing_gif && IsInA2Update())
                ExitUpdateA2();
            ui_refresh_image_viewer_frame(playing_gif);
        }
        else
        {
            g_pointer_down = false;
            g_viewer_drag_armed = false;
        }
        break;
#endif

    case EVT_POINTERUP:
        if (g_pointer_down)
        {
            g_pointer_down = false;
            if (g_viewer_dragging)
            {
                int dx = param_one - g_down_x;
                int dy = param_two - g_down_y;
                ui_apply_image_viewer_drag(g_drag_start_pan_x, g_drag_start_pan_y, dx, dy);
                g_viewer_dragging = false;
                g_viewer_drag_armed = false;
                bool playing_gif = (g_app.viewer_gif.is_open() &&
                                    g_app.viewer_gif.frame_count() > 1 &&
                                    g_app.viewer_gif_playing);
                if (!playing_gif && IsInA2Update())
                    ExitUpdateA2();
                ui_refresh_image_viewer_frame(playing_gif);
                break;
            }
            g_viewer_drag_armed = false;
            if (g_suppress_next_up)
            {
                g_suppress_next_up = false;
                break;
            }
            int dx = param_one - g_down_x;
            int dy = param_two - g_down_y;
            int swipe_thresh = g_app.ui.sc(85);
            int tap_thresh = g_app.ui.sc(60);
            if (g_app.state == STATE_ARTICLE && abs(dx) >= swipe_thresh && abs(dx) > abs(dy) * 3 / 2)
            {
                if (dx < 0)
                    ui_handle_next_key();
                else
                    ui_handle_prev_key();
            }
            else if (abs(dx) < tap_thresh && abs(dy) < tap_thresh)
            {
                ui_handle_tap(param_one, param_two);
            }
        }
        break;

    case EVT_KEYPRESS:
        if (param_one == IV_KEY_PREV || param_one == IV_KEY_PREV2)
        {
            ui_handle_prev_key();
            return 1;
        }
        if (param_one == IV_KEY_NEXT || param_one == IV_KEY_NEXT2)
        {
            ui_handle_next_key();
            return 1;
        }
        if (param_one == HWKEY_PREV)
        {
            ui_handle_back_key();
            return 1;
        }
        break;

    case EVT_ORIENTATION:
        handle_orientation_change(param_one);
        break;

    case EVT_EXIT:
        shutdown_app();
        break;

    default:
        break;
    }

    return 0;
}
