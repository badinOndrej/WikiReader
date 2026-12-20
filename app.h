#ifndef WIKI_READER_APP_H
#define WIKI_READER_APP_H

#include "html_parser.h"
#include "image_loader.h"
#include "inkview.h"
#include "layout.h"
#include "storage.h"
#include "wiki_api.h"

#include <set>
#include <string>
#include <vector>

#define APP_DATA_DIR FLASHDIR "/WikiReader"
#define DB_PATH      APP_DATA_DIR "/wikireader.sqlite3"

struct UiMetrics
{
    float scale;
    int dpi;

    int status_h;
    int header_h;
    int search_h;
    int tabs_h;
    int footer_h;
    int reader_top_h;
    int reader_bot_h;
    int reader_margin_x;
    int reader_margin_y;
    int hdr_btn_h;

    UiMetrics()
        : scale(1.0f), dpi(300),
          status_h(34), header_h(80), search_h(80), tabs_h(66), footer_h(78),
          reader_top_h(80), reader_bot_h(78),
          reader_margin_x(36), reader_margin_y(18), hdr_btn_h(52)
    {}

    int sc(int px) const
    {
        if (px == 0) return 0;
        int v = (int)(px * scale + (px > 0 ? 0.5f : -0.5f));
        if (px > 0 && v < 1) v = 1;
        if (px < 0 && v > -1) v = -1;
        return v;
    }

    int header_top() const { return status_h; }
    int header_bottom() const { return status_h + header_h; }
    int reader_top_bottom() const { return status_h + reader_top_h; }

    void update(int screen_w, int screen_h, int device_dpi, bool show_status_bar);
};

enum AppState
{
    STATE_HOME = 0,
    STATE_ARTICLE,
    STATE_TOC,
    STATE_LANGS,
    STATE_SETTINGS,
    STATE_GOTO_PAGE,
    STATE_IMAGE_VIEW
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
    UiMetrics ui;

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
    std::string search_lang;
    std::string search_suggestion;
    std::string search_exact_title;
    std::vector<WikiSearchResult> search_results;
    std::vector<SavedArticleMeta> saved_list;
    std::vector<HistoryItem> history_list;

    // Home screen discovery feed (Featured Article / On This Day)
    WikiDiscoveryFeed discovery_feed;
    bool discovery_loaded;

    // Article reader state
    bool has_article;
    WikiArticleRaw raw_article;
    ParsedArticle parsed_article;
    PaginatedDoc paginated;
    int article_page;
    bool article_saved;
    bool article_from_cache_only;
    int partial_flip_count;
    std::set<int> expanded_groups;

    // Inline footnote popup overlay state (rendered over STATE_ARTICLE)
    bool citation_popup_open;
    std::string citation_popup_id;
    std::string citation_popup_label;

    // Find-in-article state
    bool find_active;
    std::string find_query;
    std::vector<ArticleFindMatch> find_matches;
    int find_current_idx;

    // Native PocketBook dictionary lookup popup state (rendered over STATE_ARTICLE)
    bool dict_popup_open;
    bool dict_picker_open;
    std::string dict_query_word;
    FindHighlightRect dict_word_rect;
    std::string dict_headword;
    std::string dict_definition;
    int dict_match_status; // LOOKUP_WORD_NOT_FOUND / SIMILAR / EXACT
    int dict_def_page;
    int dict_picker_page;
    std::vector<std::string> dict_available;
    std::string dict_active_name;

    // Navigation history (Back / Forward)
    std::vector<NavEntry> back_stack;
    std::vector<NavEntry> forward_stack;

    // Overlay pagination
    int toc_page;
    int langs_page;
    int goto_target_page;
    bool langs_for_article;
    bool langs_for_ui;
    std::vector<WikiLangLink> sorted_langlinks;

    // Image viewer state
    std::string viewer_img_url;
    std::string viewer_img_caption;
    std::vector<uint8_t> viewer_img_bytes;
    ibitmap *viewer_bmp;
    GifPlayer viewer_gif;
    bool viewer_gif_playing;
    int viewer_src_w;
    int viewer_src_h;
    bool viewer_zoomed;
    double viewer_pan_x; // 0.0 .. 1.0
    double viewer_pan_y; // 0.0 .. 1.0

    // Keyboard buffer
    char kbd_buf[256];

    AppContext();
};

extern AppContext g_app;

void init_app();
void shutdown_app();
int main_handler(int event_type, int param_one, int param_two);

void reload_reader_fonts_and_repaginate();
void reparse_and_repaginate_current_article();
void toggle_collapsible_group(int group_id);
void handle_orientation_change(int new_orientation);
void open_article(const std::string &lang, const std::string &title,
                  bool push_back_stack, bool force_refresh = false,
                  const std::string &target_anchor = "", int preferred_page = -1);
void perform_search(const std::string &query);
void open_random_article();
void toggle_save_current_article();
void open_image_viewer(const std::string &url, const std::string &caption);
void close_image_viewer();
void rebuild_image_viewer_bitmap();
void viewer_gif_toggle_play();
void viewer_gif_step(int delta);
void start_find_in_article(const std::string &query);
void step_find_in_article(int delta);
void clear_find_in_article();
void open_dictionary_for_word(const std::string &word, const FindHighlightRect &rect);
void dict_step_entry(int delta);
void dict_select_dictionary(const std::string &name);
void close_dictionary_popup();
bool should_full_refresh_on_flip();
void load_discovery_feed_if_needed(bool force_refresh = false, bool redraw_if_changed = true);
void refresh_home_lists();

#endif // WIKI_READER_APP_H
