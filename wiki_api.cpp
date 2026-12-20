#include "wiki_api.h"
#include "json.h"
#include "utils.h"

#include "inkview.h"

#include <curl/curl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace
{
const char *WIKI_USER_AGENT = "PocketBookWikiReader/1.0 (Native InkView e-ink client; libcurl)";

size_t curl_write_string(void *ptr, size_t size, size_t nmemb, void *userdata)
{
    size_t total = size * nmemb;
    std::string *s = (std::string *)userdata;
    if (s->size() + total > 12 * 1024 * 1024) // 12 MB safety cap
        return 0;
    s->append((const char *)ptr, total);
    return total;
}

size_t curl_write_bytes(void *ptr, size_t size, size_t nmemb, void *userdata)
{
    size_t total = size * nmemb;
    std::vector<uint8_t> *v = (std::vector<uint8_t> *)userdata;
    if (v->size() + total > 4 * 1024 * 1024) // 4 MB cap per image
        return 0;
    const uint8_t *b = (const uint8_t *)ptr;
    v->insert(v->end(), b, b + total);
    return total;
}

std::string find_ca_bundle()
{
    const char *candidates[] = {
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/ca-bundle.pem",
        "/etc/ssl/cert.pem",
        "/usr/share/ssl/certs/ca-bundle.crt"
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++)
    {
        if (access(candidates[i], R_OK) == 0)
            return std::string(candidates[i]);
    }
    return "";
}

void configure_common_curl(CURL *curl, long timeout_sec)
{
    curl_easy_setopt(curl, CURLOPT_USERAGENT, WIKI_USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout_sec);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, ""); // enable gzip/deflate automatically
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    std::string ca = find_ca_bundle();
    if (!ca.empty())
        curl_easy_setopt(curl, CURLOPT_CAINFO, ca.c_str());
}

bool http_get_string(const std::string &url, std::string &out_body, std::string *err_out,
                     bool allow_connect = true, long timeout_sec = 25L)
{
    out_body.clear();
    if (allow_connect)
    {
        if (!wiki_ensure_network(err_out))
            return false;
    }
    else
    {
#ifndef WIKI_SIMULATOR
        iv_netinfo *ni = NetInfo();
        if (!ni || !ni->connected)
        {
            if (err_out) *err_out = "Offline";
            return false;
        }
#endif
    }

    CURL *curl = curl_easy_init();
    if (!curl)
    {
        if (err_out) *err_out = "Failed to initialize HTTP client";
        return false;
    }

    configure_common_curl(curl, timeout_sec);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_string);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out_body);

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK)
    {
        if (err_out)
            *err_out = std::string("Network error: ") + curl_easy_strerror(res);
        return false;
    }
    if (http_code < 200 || http_code >= 300)
    {
        char buf[64];
        snprintf(buf, sizeof(buf), "HTTP error %ld", http_code);
        if (err_out) *err_out = buf;
        return false;
    }
    return true;
}
} // namespace

void wiki_api_init()
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void wiki_api_cleanup()
{
    curl_global_cleanup();
}

bool wiki_ensure_network(std::string *err_out)
{
#ifdef WIKI_SIMULATOR
    (void)err_out;
    return true;
#else
    iv_netinfo *ni = NetInfo();
    if (ni && ni->connected)
        return true;

    int res = NetConnect2(NULL, true);
    if (res == NET_OK)
        return true;

    ni = NetInfo();
    if (ni && ni->connected)
        return true;

    if (err_out)
    {
        const char *ne = NetError(res);
        *err_out = (ne && ne[0]) ? std::string("Wi-Fi: ") + ne : "Could not connect to Wi-Fi";
    }
    return false;
#endif
}

bool parse_wiki_search_json(const std::string &body, WikiSearchResponse &out, std::string *err_out)
{
    out = WikiSearchResponse();

    JsonValue root;
    std::string jerr;
    if (!json_parse(body, root, &jerr))
    {
        if (err_out) *err_out = "Invalid JSON response: " + jerr;
        return false;
    }

    const JsonValue *qobj = root.get("query");
    if (!qobj || !qobj->is_object())
        return true;

    // 1. "Did you mean..." suggestion from query.searchinfo.suggestion
    const JsonValue *sinfo = qobj->get("searchinfo");
    if (sinfo && sinfo->is_object())
    {
        out.suggestion = trim_whitespace(strip_html_tags(sinfo->get_string("suggestion")));
    }

    // 2. Exact title / redirect target shortcut from query.pages[0]
    const JsonValue *pages = qobj->get("pages");
    if (pages && pages->is_array() && !pages->arr_val.empty())
    {
        const JsonValue &p0 = pages->arr_val[0];
        bool missing = p0.get_bool("missing", false);
        bool invalid = p0.get_bool("invalid", false);
        int ns = p0.get_int("ns", 0);
        std::string ptitle = trim_whitespace(p0.get_string("title"));
        if (!missing && !invalid && ns == 0 && !ptitle.empty())
        {
            out.exact_title = ptitle;
        }
    }

    // 3. Full-text search hits
    const JsonValue *sarr = qobj->get("search");
    if (sarr && sarr->is_array())
    {
        for (size_t i = 0; i < sarr->arr_val.size(); i++)
        {
            const JsonValue &item = sarr->arr_val[i];
            WikiSearchResult r;
            r.title = item.get_string("title");
            r.snippet = strip_html_tags(item.get_string("snippet"));
            if (!r.title.empty())
                out.results.push_back(r);
        }
    }

    return true;
}

bool wiki_search(const std::string &lang, const std::string &query,
                 WikiSearchResponse &out, std::string *err_out)
{
    out = WikiSearchResponse();
    std::string clean_q = trim_whitespace(query);
    if (clean_q.empty())
        return true;

    std::string lc = sanitize_lang_code(lang);
    std::string url = "https://" + lc + ".wikipedia.org/w/api.php"
                      "?action=query&list=search&srsearch=" + url_encode(clean_q) +
                      "&srlimit=20&srprop=snippet&srinfo=totalhits|suggestion";

    // Also resolve exact page title / redirect in the same request when query is a valid single title
    if (clean_q.find('|') == std::string::npos && clean_q.size() <= 180)
    {
        url += "&titles=" + url_encode(clean_q) + "&redirects=1";
    }
    url += "&format=json&formatversion=2&utf8=1";

    std::string body;
    if (!http_get_string(url, body, err_out))
        return false;

    return parse_wiki_search_json(body, out, err_out);
}

bool wiki_random_title(const std::string &lang, std::string &out_title, std::string *err_out)
{
    out_title.clear();
    std::string lc = sanitize_lang_code(lang);
    std::string url = "https://" + lc + ".wikipedia.org/w/api.php"
                      "?action=query&list=random&rnnamespace=0&rnlimit=1&format=json&formatversion=2&utf8=1";

    std::string body;
    if (!http_get_string(url, body, err_out))
        return false;

    JsonValue root;
    std::string jerr;
    if (!json_parse(body, root, &jerr))
    {
        if (err_out) *err_out = "Invalid JSON response: " + jerr;
        return false;
    }

    const JsonValue *qobj = root.get("query");
    const JsonValue *rarr = qobj ? qobj->get("random") : NULL;
    if (!rarr || !rarr->is_array() || rarr->arr_val.empty())
    {
        if (err_out) *err_out = "No random article returned";
        return false;
    }

    out_title = rarr->arr_val[0].get_string("title");
    if (out_title.empty())
    {
        if (err_out) *err_out = "Empty article title";
        return false;
    }
    return true;
}

bool wiki_fetch_article(const std::string &lang, const std::string &title,
                        WikiArticleRaw &out_article, std::string *err_out)
{
    out_article = WikiArticleRaw();
    std::string lc = sanitize_lang_code(lang);
    std::string norm_title = normalize_wiki_title(title);
    if (norm_title.empty())
    {
        if (err_out) *err_out = "Empty article title";
        return false;
    }

    std::string url = "https://" + lc + ".wikipedia.org/w/api.php"
                      "?action=parse&page=" + url_encode(norm_title) +
                      "&prop=text|displaytitle|sections|langlinks"
                      "&redirects=1&disableeditsection=1&disabletoc=1"
                      "&format=json&formatversion=2&utf8=1";

    std::string body;
    if (!http_get_string(url, body, err_out))
        return false;

    JsonValue root;
    std::string jerr;
    if (!json_parse(body, root, &jerr))
    {
        if (err_out) *err_out = "Invalid JSON response: " + jerr;
        return false;
    }

    const JsonValue *err_obj = root.get("error");
    if (err_obj && err_obj->is_object())
    {
        std::string info = err_obj->get_string("info");
        if (err_out) *err_out = info.empty() ? "Article not found" : info;
        return false;
    }

    const JsonValue *parse = root.get("parse");
    if (!parse || !parse->is_object())
    {
        if (err_out) *err_out = "Unexpected API response";
        return false;
    }

    out_article.lang = lc;
    out_article.title = parse->get_string("title", norm_title);
    std::string dt = strip_html_tags(parse->get_string("displaytitle"));
    out_article.display_title = dt.empty() ? out_article.title : dt;
    out_article.html = parse->get_string("text");

    const JsonValue *secs = parse->get("sections");
    if (secs && secs->is_array())
    {
        for (size_t i = 0; i < secs->arr_val.size(); i++)
        {
            const JsonValue &s = secs->arr_val[i];
            WikiSection ws;
            ws.level = s.get_int("toclevel", 1);
            ws.number = s.get_string("number");
            ws.title = strip_html_tags(s.get_string("line"));
            ws.anchor = s.get_string("anchor");
            if (!ws.title.empty())
                out_article.sections.push_back(ws);
        }
    }

    const JsonValue *lls = parse->get("langlinks");
    if (lls && lls->is_array())
    {
        for (size_t i = 0; i < lls->arr_val.size(); i++)
        {
            const JsonValue &l = lls->arr_val[i];
            WikiLangLink wl;
            wl.lang = sanitize_lang_code(l.get_string("lang"));
            wl.autonym = l.get_string("autonym");
            wl.title = l.get_string("title");
            if (wl.autonym.empty()) wl.autonym = wl.lang;
            if (!wl.lang.empty() && !wl.title.empty())
                out_article.langlinks.push_back(wl);
        }
    }

    return true;
}

bool wiki_fetch_binary(const std::string &url, std::vector<uint8_t> &out_bytes,
                       std::string *err_out)
{
    out_bytes.clear();
    if (url.empty())
        return false;
    if (!wiki_ensure_network(err_out))
        return false;

    CURL *curl = curl_easy_init();
    if (!curl)
        return false;

    configure_common_curl(curl, 15L);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_bytes);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out_bytes);

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || http_code < 200 || http_code >= 300)
    {
        out_bytes.clear();
        if (err_out)
            *err_out = (res != CURLE_OK) ? curl_easy_strerror(res) : "HTTP image fetch error";
        return false;
    }
    return !out_bytes.empty();
}

namespace
{
// Wikimedia official $wgThumbnailSteps (non-standard widths risk HTTP 429)
int snap_wikimedia_step(int desired)
{
    static const int STEPS[] = {120, 250, 330, 500, 960, 1280, 1920};
    int best = STEPS[0];
    for (size_t i = 0; i < sizeof(STEPS) / sizeof(STEPS[0]); i++)
    {
        if (STEPS[i] <= desired)
            best = STEPS[i];
    }
    return best;
}

bool parse_wikimedia_thumb_width(const std::string &u, size_t &num_start, size_t &px_pos, int &out_w)
{
    if (u.find("/thumb/") == std::string::npos) return false;
    size_t last_slash = u.rfind('/');
    if (last_slash == std::string::npos || last_slash + 1 >= u.size()) return false;

    size_t p = u.find("px-", last_slash + 1);
    if (p == std::string::npos || p <= last_slash + 1) return false;

    // Scan backwards from "px-" to capture digits even after prefixes like "page1-250px-"
    size_t dstart = p;
    while (dstart > last_slash + 1 && u[dstart - 1] >= '0' && u[dstart - 1] <= '9')
        dstart--;
    if (dstart == p) return false;
    if (dstart > last_slash + 1 && u[dstart - 1] != '-') return false;

    int w = atoi(u.substr(dstart, p - dstart).c_str());
    if (w <= 0) return false;

    num_start = dstart;
    px_pos = p;
    out_w = w;
    return true;
}

std::string rewrite_wikimedia_thumb_width(const std::string &u, int target_step)
{
    size_t num_start = 0, px_pos = 0;
    int cur_w = 0;
    if (!parse_wikimedia_thumb_width(u, num_start, px_pos, cur_w))
        return u;
    if (cur_w == target_step)
        return u;
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", target_step);
    return u.substr(0, num_start) + buf + u.substr(px_pos);
}

std::string derive_wikimedia_original_url(const std::string &u)
{
    // Convert .../commons/thumb/a/ab/File.jpg/250px-File.jpg -> .../commons/a/ab/File.jpg
    // Only for direct raster formats (.jpg/.jpeg/.png) so we never pull raw .svg/.tif/.pdf
    size_t thumb_pos = u.find("/thumb/");
    if (thumb_pos == std::string::npos) return "";
    size_t last_slash = u.rfind('/');
    if (last_slash == std::string::npos || last_slash <= thumb_pos + 7) return "";

    std::string orig = u.substr(0, thumb_pos) + "/" + u.substr(thumb_pos + 7, last_slash - (thumb_pos + 7));
    std::string low = to_lower_ascii(orig);
    size_t n = low.size();
    bool ok_ext = (n > 4 && low.compare(n - 4, 4, ".jpg") == 0) ||
                  (n > 5 && low.compare(n - 5, 5, ".jpeg") == 0) ||
                  (n > 4 && low.compare(n - 4, 4, ".png") == 0) ||
                  (n > 4 && low.compare(n - 4, 4, ".gif") == 0);
    return ok_ext ? orig : "";
}
} // namespace

std::string wiki_normalize_image_url(const std::string &raw_url, int max_width_px)
{
    std::string u = trim_whitespace(raw_url);
    if (u.empty()) return "";
    if (u.compare(0, 2, "//") == 0)
        u = "https:" + u;
    else if (u.compare(0, 1, "/") == 0)
        u = "https://upload.wikimedia.org" + u;

    if (u.compare(0, 7, "http://") != 0 && u.compare(0, 8, "https://") != 0)
        return "";

    size_t num_start = 0, px_pos = 0;
    int cur_w = 0;
    if (max_width_px > 0 && parse_wikimedia_thumb_width(u, num_start, px_pos, cur_w))
    {
        int cap = snap_wikimedia_step(max_width_px);
        if (cur_w > cap)
            u = rewrite_wikimedia_thumb_width(u, cap);
        else if (cur_w < 250)
            u = rewrite_wikimedia_thumb_width(u, std::min(cap, 330));
    }

    return u;
}

std::vector<std::string> wiki_hires_image_candidates(const std::string &url)
{
    std::vector<std::string> out;
    std::string u = trim_whitespace(url);
    if (u.empty()) return out;

    size_t num_start = 0, px_pos = 0;
    int cur_w = 0;
    if (!parse_wikimedia_thumb_width(u, num_start, px_pos, cur_w))
        return out;

    auto push_unique = [&](const std::string &cand) {
        if (cand.empty() || cand == u) return;
        for (size_t i = 0; i < out.size(); i++)
            if (out[i] == cand) return;
        out.push_back(cand);
    };

    std::string orig = derive_wikimedia_original_url(u);
    bool orig_is_gif = (orig.size() > 4 &&
                        to_lower_ascii(orig.substr(orig.size() - 4)) == ".gif");

    // For GIFs, prefer the original file first so animated GIFs keep all frames
    // (even when the inline thumbnail was a static .gif.png preview)
    if (orig_is_gif)
        push_unique(orig);

    // Try Wikimedia standard high-res steps first, then original raster file if smaller than 960px
    if (cur_w < 1280) push_unique(rewrite_wikimedia_thumb_width(u, 1280));
    if (cur_w < 960)  push_unique(rewrite_wikimedia_thumb_width(u, 960));

    if (!orig_is_gif && !orig.empty()) push_unique(orig);

    if (cur_w < 500)  push_unique(rewrite_wikimedia_thumb_width(u, 500));
    return out;
}

std::string serialize_sections_json(const std::vector<WikiSection> &sections)
{
    std::string out = "[";
    for (size_t i = 0; i < sections.size(); i++)
    {
        if (i > 0) out.push_back(',');
        char lvl[32];
        snprintf(lvl, sizeof(lvl), "%d", sections[i].level);
        out += "{\"l\":";
        out += lvl;
        out += ",\"n\":";
        out += json_escape_string(sections[i].number);
        out += ",\"t\":";
        out += json_escape_string(sections[i].title);
        out += ",\"a\":";
        out += json_escape_string(sections[i].anchor);
        out += "}";
    }
    out.push_back(']');
    return out;
}

void deserialize_sections_json(const std::string &json_str, std::vector<WikiSection> &out)
{
    out.clear();
    if (json_str.empty()) return;
    JsonValue root;
    if (!json_parse(json_str, root) || !root.is_array()) return;
    for (size_t i = 0; i < root.arr_val.size(); i++)
    {
        const JsonValue &v = root.arr_val[i];
        WikiSection s;
        s.level = v.get_int("l", 1);
        s.number = v.get_string("n");
        s.title = v.get_string("t");
        s.anchor = v.get_string("a");
        if (!s.title.empty())
            out.push_back(s);
    }
}

std::string serialize_langlinks_json(const std::vector<WikiLangLink> &links)
{
    std::string out = "[";
    for (size_t i = 0; i < links.size(); i++)
    {
        if (i > 0) out.push_back(',');
        out += "{\"l\":";
        out += json_escape_string(links[i].lang);
        out += ",\"a\":";
        out += json_escape_string(links[i].autonym);
        out += ",\"t\":";
        out += json_escape_string(links[i].title);
        out += "}";
    }
    out.push_back(']');
    return out;
}

void deserialize_langlinks_json(const std::string &json_str, std::vector<WikiLangLink> &out)
{
    out.clear();
    if (json_str.empty()) return;
    JsonValue root;
    if (!json_parse(json_str, root) || !root.is_array()) return;
    for (size_t i = 0; i < root.arr_val.size(); i++)
    {
        const JsonValue &v = root.arr_val[i];
        WikiLangLink l;
        l.lang = v.get_string("l");
        l.autonym = v.get_string("a");
        l.title = v.get_string("t");
        if (!l.lang.empty() && !l.title.empty())
            out.push_back(l);
    }
}

namespace
{
bool is_ignored_discovery_title(const std::string &canonical)
{
    if (canonical.empty()) return true;
    if (canonical.find(':') != std::string::npos) return true; // Special:, Wikipedia:, File:, etc.
    std::string low = to_lower_ascii(canonical);
    std::replace(low.begin(), low.end(), '_', ' ');
    if (low == "main page" || low == "hlavní strana" || low == "hauptseite" ||
        low == "accueil principal" || low == "strona główna" || low == "pagina principale")
        return true;
    return false;
}

void extract_rest_page_titles(const JsonValue &obj, std::string &canonical, std::string &display)
{
    canonical.clear();
    display.clear();
    const JsonValue *titles = obj.get("titles");
    if (titles && titles->is_object())
    {
        canonical = titles->get_string("canonical");
        display = titles->get_string("normalized");
    }
    if (canonical.empty())
        canonical = obj.get_string("title");
    if (display.empty())
    {
        std::string dt = obj.get_string("displaytitle");
        if (!dt.empty())
            display = collapse_whitespace(decode_html_entities(strip_html_tags(dt)));
    }
    if (display.empty())
    {
        display = canonical;
        std::replace(display.begin(), display.end(), '_', ' ');
    }
    canonical = normalize_wiki_title(canonical);
}
} // namespace

bool parse_wiki_discovery_json(const std::string &lang, const std::string &date_key,
                               const std::string &body, WikiDiscoveryFeed &out)
{
    out = WikiDiscoveryFeed();
    out.lang = sanitize_lang_code(lang);
    out.date_key = date_key;

    JsonValue root;
    if (!json_parse(body, root) || !root.is_object())
        return false;

    std::string used_featured_title;

    // 1. Today's Featured Article (tfa)
    const JsonValue *tfa = root.get("tfa");
    if (tfa && tfa->is_object())
    {
        std::string canon, disp;
        extract_rest_page_titles(*tfa, canon, disp);
        std::string ext = collapse_whitespace(tfa->get_string("extract"));
        if (!canon.empty() && !is_ignored_discovery_title(canon))
        {
            out.has_featured = true;
            out.featured.label = "Featured Article";
            out.featured.title = canon;
            out.featured.display_title = disp;
            out.featured.extract = ext;
            used_featured_title = canon;
        }
    }

    // 1b. Fallback to top Popular Today article from mostread (e.g. for wikis without TFA)
    const JsonValue *mostread = root.get("mostread");
    const JsonValue *mr_articles = (mostread && mostread->is_object()) ? mostread->get("articles") : NULL;
    if (!out.has_featured && mr_articles && mr_articles->is_array())
    {
        for (size_t i = 0; i < mr_articles->arr_val.size(); i++)
        {
            const JsonValue &a = mr_articles->arr_val[i];
            if (!a.is_object()) continue;
            std::string canon, disp;
            extract_rest_page_titles(a, canon, disp);
            if (is_ignored_discovery_title(canon)) continue;
            std::string ext = collapse_whitespace(a.get_string("extract"));
            if (ext.empty()) continue;

            out.has_featured = true;
            out.featured.label = "Popular Today";
            out.featured.title = canon;
            out.featured.display_title = disp;
            out.featured.extract = ext;
            used_featured_title = canon;
            break;
        }
    }

    // 2. On This Day (onthisday[])
    const JsonValue *otd = root.get("onthisday");
    if (otd && otd->is_array())
    {
        out.secondary_label = "On This Day";
        for (size_t i = 0; i < otd->arr_val.size() && out.on_this_day.size() < 3; i++)
        {
            const JsonValue &ev = otd->arr_val[i];
            if (!ev.is_object()) continue;
            std::string txt = collapse_whitespace(ev.get_string("text"));
            if (txt.empty()) continue;

            WikiOnThisDayItem item;
            item.year = ev.get_int("year", 0);
            item.text = txt;

            const JsonValue *pages = ev.get("pages");
            if (pages && pages->is_array())
            {
                for (size_t pi = 0; pi < pages->arr_val.size(); pi++)
                {
                    if (!pages->arr_val[pi].is_object()) continue;
                    std::string canon, disp;
                    extract_rest_page_titles(pages->arr_val[pi], canon, disp);
                    if (!is_ignored_discovery_title(canon))
                    {
                        item.article_title = canon;
                        item.article_display_title = disp;
                        break;
                    }
                }
            }
            if (!item.article_title.empty())
                out.on_this_day.push_back(item);
        }
    }

    // 2b. Fallback to In the News (news[]) if On This Day isn't published for this language
    if (out.on_this_day.empty())
    {
        const JsonValue *news = root.get("news");
        if (news && news->is_array())
        {
            out.secondary_label = "In the News";
            for (size_t i = 0; i < news->arr_val.size() && out.on_this_day.size() < 3; i++)
            {
                const JsonValue &nv = news->arr_val[i];
                if (!nv.is_object()) continue;
                std::string story = collapse_whitespace(decode_html_entities(strip_html_tags(nv.get_string("story"))));
                if (story.empty()) continue;

                WikiOnThisDayItem item;
                item.year = 0;
                item.text = story;

                const JsonValue *links = nv.get("links");
                if (links && links->is_array())
                {
                    for (size_t li = 0; li < links->arr_val.size(); li++)
                    {
                        if (!links->arr_val[li].is_object()) continue;
                        std::string canon, disp;
                        extract_rest_page_titles(links->arr_val[li], canon, disp);
                        if (!is_ignored_discovery_title(canon))
                        {
                            item.article_title = canon;
                            item.article_display_title = disp;
                            break;
                        }
                    }
                }
                if (!item.article_title.empty())
                    out.on_this_day.push_back(item);
            }
        }
    }

    // 2c. Final fallback: Trending Today from mostread.articles[]
    if (out.on_this_day.empty() && mr_articles && mr_articles->is_array())
    {
        out.secondary_label = "Trending Today";
        for (size_t i = 0; i < mr_articles->arr_val.size() && out.on_this_day.size() < 3; i++)
        {
            const JsonValue &a = mr_articles->arr_val[i];
            if (!a.is_object()) continue;
            std::string canon, disp;
            extract_rest_page_titles(a, canon, disp);
            if (is_ignored_discovery_title(canon) || canon == used_featured_title) continue;
            std::string ext = collapse_whitespace(a.get_string("extract"));
            if (ext.empty()) continue;

            WikiOnThisDayItem item;
            item.year = 0;
            item.text = ext;
            item.article_title = canon;
            item.article_display_title = disp;
            out.on_this_day.push_back(item);
        }
    }

    return out.has_featured || !out.on_this_day.empty();
}

bool wiki_fetch_discovery_feed(const std::string &lang, WikiDiscoveryFeed &out,
                               std::string *out_raw_json,
                               bool allow_connect,
                               std::string *err_out)
{
    std::string lc = sanitize_lang_code(lang);
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);

    char date_path[32];
    char date_key[32];
    snprintf(date_path, sizeof(date_path), "%04d/%02d/%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    snprintf(date_key, sizeof(date_key), "%04d-%02d-%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);

    std::string url = "https://" + lc + ".wikipedia.org/api/rest_v1/feed/featured/" + date_path;
    std::string body;
    if (!http_get_string(url, body, err_out, allow_connect, allow_connect ? 15L : 7L))
        return false;

    if (!parse_wiki_discovery_json(lc, date_key, body, out))
    {
        if (err_out) *err_out = "No featured feed available for this language";
        return false;
    }

    if (out_raw_json)
        *out_raw_json = body;
    return true;
}
