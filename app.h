#ifndef WIKI_READER_APP_H
#define WIKI_READER_APP_H

#include "html_parser.h"
#include "inkview.h"
#include "layout.h"
#include "storage.h"
#include "wiki_api.h"

#include <string>
#include <vector>

#define APP_DATA_DIR FLASHDIR "/WikiReader"
#define DB_PATH      APP_DATA_DIR "/wikireader.sqlite3"

constexpr int UI_HEADER_H     = 80;
constexpr int UI_SEARCH_H     = 80;
constexpr int UI_TABS_H       = 66;
constexpr int UI_FOOTER_H     = 78;
constexpr int READER_TOP_H    = UI_HEADER_H;
constexpr int READER_BOT_H    = UI_FOOTER_H;
constexpr int READER_MARGIN_X = 36;
constexpr int READER_MARGIN_Y = 18;

enum AppState
{
    STATE_HOME = 0,
    STATE_ARTICLE,
    STATE_TOC,
    STATE_LANGS,
    STATE_SETTINGS
};

enum HomeTab
{
    TAB_SEARCH = 0,
    TAB_SAVED,
    TAB_HISTORY
};

struct NavEntry
{
    std::string lang;
    std::string title;
    int page;
};

struct AppContext
{
    int width;
    int height;

    ifont *font_title;
    ifont *font_bold;
    ifont *font_regular;
    ifont *font_small;
    ReaderFonts reader_fonts;

    AppSettings settings;
    AppState state;
    AppState return_state; // for overlays like SETTINGS / LANGS

    // Home state
    HomeTab home_tab;
    int home_page;
    std::string last_search_query;
    std::vector<WikiSearchResult> search_results;
    std::vector<SavedArticleMeta> saved_list;
    std::vector<HistoryItem> history_list;

    // Article reader state
    bool has_article;
    WikiArticleRaw raw_article;
    ParsedArticle parsed_article;
    PaginatedDoc paginated;
    int article_page;
    bool article_saved;
    bool article_from_cache_only;
    int partial_flip_count;

    // Navigation history (Back / Forward)
    std::vector<NavEntry> back_stack;
    std::vector<NavEntry> forward_stack;

    // Overlay pagination
    int toc_page;
    int langs_page;
    bool langs_for_article;
    std::vector<WikiLangLink> sorted_langlinks;

    // Keyboard buffer
    char kbd_buf[256];

    AppContext();
};

extern AppContext g_app;

void init_app();
void shutdown_app();
int main_handler(int event_type, int param_one, int param_two);

void reload_reader_fonts_and_repaginate();
void open_article(const std::string &lang, const std::string &title,
                  bool push_back_stack, bool force_refresh = false,
                  const std::string &target_anchor = "", int preferred_page = -1);
void perform_search(const std::string &query);
void open_random_article();
void refresh_home_lists();

#endif // WIKI_READER_APP_H
