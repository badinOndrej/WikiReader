#ifndef WIKI_READER_STORAGE_H
#define WIKI_READER_STORAGE_H

#include "wiki_api.h"

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

struct SavedArticleMeta
{
    std::string lang;
    std::string title;
    std::string display_title;
    int last_page;
    time_t updated_at;
    bool saved;
};

struct HistoryItem
{
    int id;
    std::string lang;
    std::string title;
    std::string display_title;
    time_t visited_at;
};

struct AppSettings
{
    std::string lang;       // default "en" (Wikipedia content language)
    std::string ui_lang;    // default "en" (app interface language)
    int font_size_idx;      // 0=Small, 1=Medium, 2=Large, 3=XL
    bool use_serif;         // true=LiberationSerif, false=LiberationSans
    bool show_images;       // true=load & render inline images
    bool color_mode;        // true=RGB color (Kaleido/simulator), false=grayscale
    bool show_status_bar;   // true=show top clock/battery/Wi-Fi bar
    bool show_discovery;    // true=show Featured Article / On This Day on Home screen
    int ref_mode;           // 0=Off, 1=Popups, 2=Full (Popups + References section)
    int full_refresh_every; // 0=Never, 1=Every page, 3/5/10=Every N page flips
    std::string dict_name;  // preferred PocketBook dictionary name (empty = auto)

    AppSettings()
        : lang("en"), ui_lang("en"), font_size_idx(1), use_serif(true),
          show_images(true), color_mode(true), show_status_bar(true),
          show_discovery(true), ref_mode(1), full_refresh_every(5) {}
};

bool storage_init(const std::string &data_dir, const std::string &db_path);
void storage_close();

void storage_load_settings(AppSettings &out);
void storage_save_settings(const AppSettings &s);

bool storage_get_article(const std::string &lang, const std::string &title,
                         WikiArticleRaw &out_article, bool *out_saved = NULL, int *out_last_page = NULL);
void storage_put_article(const WikiArticleRaw &article, bool mark_saved_if_new = false);
void storage_set_article_saved(const std::string &lang, const std::string &title, bool saved);
bool storage_is_article_saved(const std::string &lang, const std::string &title);
void storage_update_article_page(const std::string &lang, const std::string &title, int page);
void storage_delete_saved_article(const std::string &lang, const std::string &title);

std::vector<SavedArticleMeta> storage_list_saved_articles();

void storage_add_history(const std::string &lang, const std::string &title, const std::string &display_title);
std::vector<HistoryItem> storage_list_history(int limit = 100);
void storage_clear_history();

bool storage_get_cached_image(const std::string &url, std::vector<uint8_t> &out_bytes);
bool storage_has_cached_image(const std::string &url);
void storage_put_cached_image(const std::string &url, const std::vector<uint8_t> &bytes);
void storage_set_saved_article_images(const std::string &lang, const std::string &title,
                                      const std::vector<std::string> &urls);

bool storage_get_discovery_cache(const std::string &lang, const std::string &date_key, std::string &out_json);
void storage_put_discovery_cache(const std::string &lang, const std::string &date_key, const std::string &json);

void storage_clear_unsaved_cache();

#endif // WIKI_READER_STORAGE_H
