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

void refresh_home_lists()
{
    g_app.saved_list = storage_list_saved_articles();
    g_app.history_list = storage_list_history(100);
}

void reload_reader_fonts_and_repaginate()
{
    double progress = 0.0;
    if (g_app.has_article && g_app.paginated.pages.size() > 1)
        progress = (double)g_app.article_page / (double)(g_app.paginated.pages.size() - 1);

    open_reader_fonts(g_app.reader_fonts, g_app.settings.font_size_idx, g_app.settings.use_serif);

    if (g_app.has_article)
    {
        int ax = READER_MARGIN_X;
        int ay = READER_TOP_H + READER_MARGIN_Y;
        int aw = g_app.width - 2 * READER_MARGIN_X;
        int ah = g_app.height - READER_TOP_H - READER_BOT_H - 2 * READER_MARGIN_Y;
        if (aw < 200) aw = 200;
        if (ah < 200) ah = 200;

        paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                         g_app.settings.show_images, g_app.settings.color_mode, g_app.paginated);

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

    int ax = READER_MARGIN_X;
    int ay = READER_TOP_H + READER_MARGIN_Y;
    int aw = g_app.width - 2 * READER_MARGIN_X;
    int ah = g_app.height - READER_TOP_H - READER_BOT_H - 2 * READER_MARGIN_Y;
    if (aw < 200) aw = 200;
    if (ah < 200) ah = 200;

    paginate_article(g_app.parsed_article, g_app.reader_fonts, ax, ay, aw, ah,
                     g_app.settings.show_images, g_app.settings.color_mode, g_app.paginated);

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

    g_app.font_title   = open_ui_font("LiberationSans-Bold", "LiberationSans", 30);
    g_app.font_bold    = open_ui_font("LiberationSans-Bold", "LiberationSans", 23);
    g_app.font_regular = open_ui_font("LiberationSans", "LiberationSans-Regular", 22);
    g_app.font_small   = open_ui_font("LiberationSans", "LiberationSans-Regular", 18);

    storage_init(APP_DATA_DIR, DB_PATH);
    storage_load_settings(g_app.settings);
    open_reader_fonts(g_app.reader_fonts, g_app.settings.font_size_idx, g_app.settings.use_serif);

    refresh_home_lists();
    g_app.home_tab = g_app.saved_list.empty() ? TAB_SEARCH : TAB_SAVED;
    g_app.state = STATE_HOME;

    ui_draw_current_screen(true);
}

void shutdown_app()
{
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
            if (g_app.state == STATE_ARTICLE && abs(dx) >= 85 && abs(dx) > abs(dy) * 3 / 2)
            {
                if (dx < 0)
                    ui_handle_next_key();
                else
                    ui_handle_prev_key();
            }
            else if (abs(dx) < 60 && abs(dy) < 60)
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

    case EVT_EXIT:
        shutdown_app();
        break;

    default:
        break;
    }

    return 0;
}
