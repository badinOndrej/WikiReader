#include "app.h"
#include "image_loader.h"
#include "ui.h"
#include "utils.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

AppContext g_app;

namespace
{
bool g_pointer_down = false;
int g_down_x = 0;
int g_down_y = 0;
bool g_suppress_next_up = false;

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
void status_bar_timer_cb()
{
    ui_refresh_status_bar_if_changed();
    SetWeakTimer("wiki_status_tick", status_bar_timer_cb, 30000);
}
} // namespace

AppContext::AppContext()
    : width(0), height(0),
      font_title(NULL), font_bold(NULL), font_regular(NULL), font_small(NULL),
      state(STATE_HOME), return_state(STATE_HOME),
      home_tab(TAB_SAVED), home_page(0),
      has_article(false), article_page(0), article_saved(false),
      article_from_cache_only(false), partial_flip_count(0),
      toc_page(0), langs_page(0), langs_for_article(false)
{
    memset(kbd_buf, 0, sizeof(kbd_buf));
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
    status_h        = show_status_bar ? sc(34) : 0;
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
    SetOrientation(new_orientation);

    int new_w = ScreenWidth();
    int new_h = ScreenHeight();
    if (new_w <= 0 || new_h <= 0)
        return;

    if (new_w == g_app.width && new_h == g_app.height)
    {
        ui_draw_current_screen(true);
        return;
    }

    double progress = 0.0;
    if (g_app.has_article && g_app.paginated.pages.size() > 1)
        progress = (double)g_app.article_page / (double)(g_app.paginated.pages.size() - 1);

    g_app.width = new_w;
    g_app.height = new_h;

    // Re-decode cached images for the new viewport aspect/width
    image_memcache_clear();

    if (g_app.has_article)
    {
        int ax = g_app.ui.reader_margin_x;
        int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
        int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
        int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
        if (aw < 160) aw = 160;
        if (ah < 160) ah = 160;

        paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                         g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale, g_app.paginated);

        int max_p = (int)g_app.paginated.pages.size() - 1;
        if (max_p < 0) max_p = 0;
        g_app.article_page = (int)(progress * max_p + 0.5);
        if (g_app.article_page < 0) g_app.article_page = 0;
        if (g_app.article_page > max_p) g_app.article_page = max_p;

        storage_update_article_page(g_app.raw_article.lang, g_app.raw_article.title, g_app.article_page);
    }

    // Clamp overlay/home list page indices safely in ui_draw_current_screen
    g_app.partial_flip_count = 0;
    ui_draw_current_screen(true);
}

void reload_reader_fonts_and_repaginate()
{
    double progress = 0.0;
    if (g_app.has_article && g_app.paginated.pages.size() > 1)
        progress = (double)g_app.article_page / (double)(g_app.paginated.pages.size() - 1);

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
                         g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale, g_app.paginated);

        int max_p = (int)g_app.paginated.pages.size() - 1;
        if (max_p < 0) max_p = 0;
        g_app.article_page = (int)(progress * max_p + 0.5);
        if (g_app.article_page < 0) g_app.article_page = 0;
        if (g_app.article_page > max_p) g_app.article_page = max_p;
    }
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
                Message(ICON_WARNING, "Offline", "Could not refresh from Wikipedia. Showing cached version.", 2200);
            }
            else
            {
                ui_draw_current_screen(true);
                Message(ICON_ERROR, "Could not load article",
                        err.empty() ? "Failed to fetch article from Wikipedia." : err.c_str(), 3000);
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

    g_app.raw_article = raw;
    g_app.article_saved = is_saved;
    g_app.article_from_cache_only = loaded_from_cache;
    g_app.has_article = true;

    parse_wikipedia_article(g_app.raw_article, g_app.parsed_article);
    build_sorted_langlinks();

    int ax = g_app.ui.reader_margin_x;
    int ay = g_app.ui.reader_top_bottom() + g_app.ui.reader_margin_y;
    int aw = g_app.width - 2 * g_app.ui.reader_margin_x;
    int ah = g_app.height - g_app.ui.reader_top_bottom() - g_app.ui.reader_bot_h - 2 * g_app.ui.reader_margin_y;
    if (aw < 160) aw = 160;
    if (ah < 160) ah = 160;

    paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                     g_app.settings.show_images, g_app.settings.color_mode, g_app.ui.scale, g_app.paginated);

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

    storage_add_history(raw.lang, raw.title, raw.display_title);
    refresh_home_lists();

    ui_draw_current_screen(true);
}

void perform_search(const std::string &query)
{
    std::string q = trim_whitespace(query);
    if (q.empty())
        return;

    g_app.last_search_query = q;
    ui_show_status_banner("Searching \"" + q + "\" (" + to_upper_ascii(g_app.settings.lang) + ")...");

    std::vector<WikiSearchResult> results;
    std::string err;
    if (!wiki_search(g_app.settings.lang, q, results, &err))
    {
        g_app.state = STATE_HOME;
        ui_draw_current_screen(true);
        Message(ICON_ERROR, "Search failed",
                err.empty() ? "Could not search Wikipedia." : err.c_str(), 3000);
        return;
    }

    g_app.search_results.swap(results);
    g_app.home_tab = TAB_SEARCH;
    g_app.home_page = 0;
    g_app.state = STATE_HOME;
    ui_draw_current_screen(true);

    if (g_app.search_results.empty())
    {
        Message(ICON_INFORMATION, "No results", "No Wikipedia articles matched your query.", 2200);
    }
}

void open_random_article()
{
    ui_show_status_banner("Picking a random article (" + to_upper_ascii(g_app.settings.lang) + ")...");
    std::string title;
    std::string err;
    if (!wiki_random_title(g_app.settings.lang, title, &err))
    {
        ui_draw_current_screen(true);
        Message(ICON_ERROR, "Random article failed",
                err.empty() ? "Could not fetch random article." : err.c_str(), 3000);
        return;
    }
    open_article(g_app.settings.lang, title, true, false);
}

void init_app()
{
    g_app.width = ScreenWidth();
    g_app.height = ScreenHeight();

    SetPanelType(PANEL_DISABLED);
    ClearScreen();
    FullUpdate();

    wiki_api_init();
    storage_init(APP_DATA_DIR, DB_PATH);
    storage_load_settings(g_app.settings);

    g_app.ui.update(g_app.width, g_app.height, get_screen_dpi(), g_app.settings.show_status_bar);

    g_app.font_title   = open_ui_font("LiberationSans-Bold", "LiberationSans", std::max(16, g_app.ui.sc(30)));
    g_app.font_bold    = open_ui_font("LiberationSans-Bold", "LiberationSans", std::max(14, g_app.ui.sc(23)));
    g_app.font_regular = open_ui_font("LiberationSans", "LiberationSans-Regular", std::max(13, g_app.ui.sc(22)));
    g_app.font_small   = open_ui_font("LiberationSans", "LiberationSans-Regular", std::max(12, g_app.ui.sc(18)));

    open_reader_fonts(g_app.reader_fonts, g_app.settings.font_size_idx, g_app.settings.use_serif, g_app.ui.scale);

    refresh_home_lists();
    g_app.home_tab = g_app.saved_list.empty() ? TAB_SEARCH : TAB_SAVED;
    g_app.state = STATE_HOME;

    ui_draw_current_screen(true);
    SetWeakTimer("wiki_status_tick", status_bar_timer_cb, 30000);
}

void shutdown_app()
{
    ClearTimer(status_bar_timer_cb);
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
        break;

    case EVT_POINTERLONG:
        g_suppress_next_up = true;
        ui_handle_long_press(param_one, param_two);
        break;

    case EVT_POINTERUP:
        if (g_pointer_down)
        {
            g_pointer_down = false;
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
