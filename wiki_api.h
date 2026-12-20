#ifndef WIKI_READER_WIKI_API_H
#define WIKI_READER_WIKI_API_H

#include <cstdint>
#include <string>
#include <vector>

struct WikiSearchResult
{
    std::string title;
    std::string snippet;
};

struct WikiSearchResponse
{
    std::vector<WikiSearchResult> results;
    std::string suggestion;  // query.searchinfo.suggestion ("Did you mean...")
    std::string exact_title; // Resolved exact article title if query matches an existing page/redirect
};

struct WikiSection
{
    int level;          // 1 = h2, 2 = h3, 3 = h4...
    std::string number; // e.g. "1.2"
    std::string title;  // plain text
    std::string anchor; // HTML id anchor
};

struct WikiLangLink
{
    std::string lang;    // e.g. "cs", "en", "de"
    std::string autonym; // e.g. "čeština", "English"
    std::string title;   // target article title in that language
};

struct WikiArticleRaw
{
    std::string lang;
    std::string title;
    std::string display_title;
    std::string html;
    std::vector<WikiSection> sections;
    std::vector<WikiLangLink> langlinks;
};

struct WikiDiscoveryArticle
{
    std::string label;         // e.g. "Featured Article" or "Popular Today"
    std::string title;         // canonical article title
    std::string display_title; // human-readable title
    std::string extract;       // clean plain-text summary
};

struct WikiOnThisDayItem
{
    int year;                          // 0 if non-dated (e.g. In the News / Trending)
    std::string text;                  // event or summary text
    std::string article_title;         // canonical title of primary linked article
    std::string article_display_title; // human-readable title of primary linked article

    WikiOnThisDayItem() : year(0) {}
};

struct WikiDiscoveryFeed
{
    std::string lang;
    std::string date_key; // "YYYY-MM-DD"
    bool has_featured;
    WikiDiscoveryArticle featured;
    std::string secondary_label; // "On This Day", "In the News", or "Trending Today"
    std::vector<WikiOnThisDayItem> on_this_day;

    WikiDiscoveryFeed() : has_featured(false) {}
};

void wiki_api_init();
void wiki_api_cleanup();

bool wiki_ensure_network(std::string *err_out);

bool parse_wiki_search_json(const std::string &body, WikiSearchResponse &out, std::string *err_out);

bool parse_wiki_discovery_json(const std::string &lang, const std::string &date_key,
                               const std::string &body, WikiDiscoveryFeed &out);

bool wiki_fetch_discovery_feed(const std::string &lang, WikiDiscoveryFeed &out,
                               std::string *out_raw_json = NULL,
                               bool allow_connect = false,
                               std::string *err_out = NULL);

bool wiki_search(const std::string &lang, const std::string &query,
                 WikiSearchResponse &out, std::string *err_out);

bool wiki_random_title(const std::string &lang, std::string &out_title, std::string *err_out);

bool wiki_fetch_article(const std::string &lang, const std::string &title,
                        WikiArticleRaw &out_article, std::string *err_out);

bool wiki_fetch_binary(const std::string &url, std::vector<uint8_t> &out_bytes,
                       std::string *err_out);

std::string wiki_normalize_image_url(const std::string &raw_url, int max_width_px = 500);
std::vector<std::string> wiki_hires_image_candidates(const std::string &url);

std::string serialize_sections_json(const std::vector<WikiSection> &sections);
void deserialize_sections_json(const std::string &json_str, std::vector<WikiSection> &out);

std::string serialize_langlinks_json(const std::vector<WikiLangLink> &links);
void deserialize_langlinks_json(const std::string &json_str, std::vector<WikiLangLink> &out);

#endif // WIKI_READER_WIKI_API_H
