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

bool http_get_string(const std::string &url, std::string &out_body, std::string *err_out)
{
    out_body.clear();
    if (!wiki_ensure_network(err_out))
        return false;

    CURL *curl = curl_easy_init();
    if (!curl)
    {
        if (err_out) *err_out = "Failed to initialize HTTP client";
        return false;
    }

    configure_common_curl(curl, 25L);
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

bool wiki_search(const std::string &lang, const std::string &query,
                 std::vector<WikiSearchResult> &out_results, std::string *err_out)
{
    out_results.clear();
    std::string clean_q = trim_whitespace(query);
    if (clean_q.empty())
        return true;

    std::string lc = sanitize_lang_code(lang);
    std::string url = "https://" + lc + ".wikipedia.org/w/api.php"
                      "?action=query&list=search&srsearch=" + url_encode(clean_q) +
                      "&srlimit=20&srprop=snippet&format=json&formatversion=2&utf8=1";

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
    const JsonValue *sarr = qobj ? qobj->get("search") : NULL;
    if (!sarr || !sarr->is_array())
        return true;

    for (size_t i = 0; i < sarr->arr_val.size(); i++)
    {
        const JsonValue &item = sarr->arr_val[i];
        WikiSearchResult r;
        r.title = item.get_string("title");
        r.snippet = strip_html_tags(item.get_string("snippet"));
        if (!r.title.empty())
            out_results.push_back(r);
    }
    return true;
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

    // If it's a Wikimedia /thumb/ URL with a pixel width larger than max_width_px, cap it
    size_t thumb_pos = u.find("/thumb/");
    if (thumb_pos != std::string::npos && max_width_px > 0)
    {
        size_t last_slash = u.rfind('/');
        if (last_slash != std::string::npos && last_slash + 1 < u.size())
        {
            size_t px_pos = u.find("px-", last_slash + 1);
            if (px_pos != std::string::npos && px_pos > last_slash + 1)
            {
                std::string num_str = u.substr(last_slash + 1, px_pos - (last_slash + 1));
                bool all_digits = !num_str.empty();
                for (size_t i = 0; i < num_str.size(); i++)
                {
                    if (num_str[i] < '0' || num_str[i] > '9') { all_digits = false; break; }
                }
                if (all_digits)
                {
                    int w = atoi(num_str.c_str());
                    if (w > max_width_px || w < 220)
                    {
                        int target = (w > max_width_px) ? max_width_px : std::min(max_width_px, 360);
                        char buf[32];
                        snprintf(buf, sizeof(buf), "%d", target);
                        u = u.substr(0, last_slash + 1) + buf + u.substr(px_pos);
                    }
                }
            }
        }
    }

    return u;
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
