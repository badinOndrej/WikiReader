#include "storage.h"
#include "utils.h"

#include "inkview.h"
#include "sqlite3.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace
{
sqlite3 *g_db = NULL;

void exec_sql(const char *sql)
{
    if (!g_db) return;
    char *errmsg = NULL;
    if (sqlite3_exec(g_db, sql, NULL, NULL, &errmsg) != SQLITE_OK)
    {
        if (errmsg)
        {
            fprintf(stderr, "[storage] SQL error: %s\n", errmsg);
            sqlite3_free(errmsg);
        }
    }
}

std::string col_text(sqlite3_stmt *stmt, int col)
{
    const unsigned char *p = sqlite3_column_text(stmt, col);
    return p ? std::string((const char *)p) : std::string();
}

void set_setting(const char *key, const std::string &val)
{
    if (!g_db) return;
    const char *sql = "INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, val.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
}

std::string get_setting(const char *key, const std::string &def)
{
    if (!g_db) return def;
    const char *sql = "SELECT value FROM settings WHERE key = ?;";
    sqlite3_stmt *st = NULL;
    std::string out = def;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
            out = col_text(st, 0);
        sqlite3_finalize(st);
    }
    return out;
}

void prune_caches()
{
    if (!g_db) return;
    // Keep all saved articles + up to 40 most recent unsaved cached articles
    exec_sql(
        "DELETE FROM articles WHERE saved = 0 AND rowid NOT IN ("
        "  SELECT rowid FROM articles WHERE saved = 0 ORDER BY updated_at DESC LIMIT 40"
        ");"
    );
    // Keep all images pinned by saved articles + up to 150 most recent unpinned cached images
    exec_sql(
        "DELETE FROM image_cache "
        "WHERE url NOT IN (SELECT DISTINCT url FROM saved_article_images) "
        "AND rowid NOT IN ("
        "  SELECT rowid FROM image_cache "
        "  WHERE url NOT IN (SELECT DISTINCT url FROM saved_article_images) "
        "  ORDER BY updated_at DESC LIMIT 150"
        ");"
    );
}
} // namespace

bool storage_init(const std::string &data_dir, const std::string &db_path)
{
    iv_mkdir(data_dir.c_str(), 0777);
    if (sqlite3_open(db_path.c_str(), &g_db) != SQLITE_OK)
    {
        fprintf(stderr, "[storage] Failed to open DB %s: %s\n",
                db_path.c_str(), g_db ? sqlite3_errmsg(g_db) : "null");
        if (g_db)
        {
            sqlite3_close(g_db);
            g_db = NULL;
        }
        return false;
    }

    exec_sql("PRAGMA journal_mode=WAL;");
    exec_sql("PRAGMA synchronous=NORMAL;");

    exec_sql(
        "CREATE TABLE IF NOT EXISTS articles ("
        "  lang TEXT NOT NULL,"
        "  title TEXT NOT NULL,"
        "  display_title TEXT NOT NULL,"
        "  html TEXT NOT NULL,"
        "  sections_json TEXT NOT NULL DEFAULT '[]',"
        "  langlinks_json TEXT NOT NULL DEFAULT '[]',"
        "  saved INTEGER NOT NULL DEFAULT 0,"
        "  last_page INTEGER NOT NULL DEFAULT 0,"
        "  updated_at INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(lang, title)"
        ");"
    );

    exec_sql(
        "CREATE TABLE IF NOT EXISTS history ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  lang TEXT NOT NULL,"
        "  title TEXT NOT NULL,"
        "  display_title TEXT NOT NULL,"
        "  visited_at INTEGER NOT NULL DEFAULT 0"
        ");"
    );

    exec_sql(
        "CREATE TABLE IF NOT EXISTS image_cache ("
        "  url TEXT PRIMARY KEY,"
        "  data BLOB NOT NULL,"
        "  updated_at INTEGER NOT NULL DEFAULT 0"
        ");"
    );

    exec_sql(
        "CREATE TABLE IF NOT EXISTS saved_article_images ("
        "  lang TEXT NOT NULL,"
        "  title TEXT NOT NULL,"
        "  url TEXT NOT NULL,"
        "  PRIMARY KEY(lang, title, url)"
        ");"
    );

    exec_sql(
        "CREATE TABLE IF NOT EXISTS settings ("
        "  key TEXT PRIMARY KEY,"
        "  value TEXT NOT NULL"
        ");"
    );

    exec_sql(
        "CREATE TABLE IF NOT EXISTS discovery_cache ("
        "  lang TEXT PRIMARY KEY,"
        "  date_key TEXT NOT NULL,"
        "  json TEXT NOT NULL"
        ");"
    );

    return true;
}

void storage_close()
{
    if (g_db)
    {
        sqlite3_close(g_db);
        g_db = NULL;
    }
}

void storage_load_settings(AppSettings &out)
{
    out = AppSettings();
    if (!g_db) return;
    out.lang = sanitize_lang_code(get_setting("lang", "en"));
    out.ui_lang = sanitize_lang_code(get_setting("ui_lang", "en"));
    out.font_size_idx = atoi(get_setting("font_size_idx", "1").c_str());
    if (out.font_size_idx < 0) out.font_size_idx = 0;
    if (out.font_size_idx > 3) out.font_size_idx = 3;
    out.use_serif = (get_setting("use_serif", "1") != "0");
    out.show_images = (get_setting("show_images", "1") != "0");
    out.color_mode = (get_setting("color_mode", "1") != "0");
    out.show_status_bar = (get_setting("show_status_bar", "1") != "0");
    out.show_discovery = (get_setting("show_discovery", "1") != "0");
    out.ref_mode = atoi(get_setting("ref_mode", "1").c_str());
    if (out.ref_mode < 0) out.ref_mode = 0;
    if (out.ref_mode > 2) out.ref_mode = 2;
    out.full_refresh_every = atoi(get_setting("full_refresh_every", "5").c_str());
    if (out.full_refresh_every != 0 && out.full_refresh_every != 1 &&
        out.full_refresh_every != 3 && out.full_refresh_every != 5 &&
        out.full_refresh_every != 10)
        out.full_refresh_every = 5;
    out.dict_name = get_setting("dict_name", "");
}

void storage_save_settings(const AppSettings &s)
{
    if (!g_db) return;
    set_setting("lang", sanitize_lang_code(s.lang));
    set_setting("ui_lang", sanitize_lang_code(s.ui_lang));
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", s.font_size_idx);
    set_setting("font_size_idx", buf);
    set_setting("use_serif", s.use_serif ? "1" : "0");
    set_setting("show_images", s.show_images ? "1" : "0");
    set_setting("color_mode", s.color_mode ? "1" : "0");
    set_setting("show_status_bar", s.show_status_bar ? "1" : "0");
    set_setting("show_discovery", s.show_discovery ? "1" : "0");
    snprintf(buf, sizeof(buf), "%d", s.ref_mode);
    set_setting("ref_mode", buf);
    snprintf(buf, sizeof(buf), "%d", s.full_refresh_every);
    set_setting("full_refresh_every", buf);
    set_setting("dict_name", s.dict_name);
}

bool storage_get_article(const std::string &lang, const std::string &title,
                         WikiArticleRaw &out_article, bool *out_saved, int *out_last_page)
{
    if (!g_db) return false;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);

    const char *sql =
        "SELECT title, display_title, html, sections_json, langlinks_json, saved, last_page "
        "FROM articles WHERE lang = ? AND lower(title) = lower(?) LIMIT 1;";
    sqlite3_stmt *st = NULL;
    bool found = false;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
        {
            out_article = WikiArticleRaw();
            out_article.lang = lc;
            out_article.title = col_text(st, 0);
            out_article.display_title = col_text(st, 1);
            out_article.html = col_text(st, 2);
            deserialize_sections_json(col_text(st, 3), out_article.sections);
            deserialize_langlinks_json(col_text(st, 4), out_article.langlinks);
            if (out_saved) *out_saved = (sqlite3_column_int(st, 5) != 0);
            if (out_last_page) *out_last_page = sqlite3_column_int(st, 6);
            found = true;
        }
        sqlite3_finalize(st);
    }
    return found;
}

void storage_put_article(const WikiArticleRaw &article, bool mark_saved_if_new)
{
    if (!g_db || article.title.empty()) return;
    std::string lc = sanitize_lang_code(article.lang);
    std::string nt = normalize_wiki_title(article.title);

    bool already_saved = storage_is_article_saved(lc, nt);
    int saved_flag = (already_saved || mark_saved_if_new) ? 1 : 0;

    int prev_page = 0;
    {
        const char *q = "SELECT last_page FROM articles WHERE lang = ? AND title = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(g_db, q, -1, &st, NULL) == SQLITE_OK)
        {
            sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) == SQLITE_ROW)
                prev_page = sqlite3_column_int(st, 0);
            sqlite3_finalize(st);
        }
    }

    std::string sec_json = serialize_sections_json(article.sections);
    std::string ll_json = serialize_langlinks_json(article.langlinks);
    time_t now = time(NULL);

    const char *sql =
        "INSERT OR REPLACE INTO articles "
        "(lang, title, display_title, html, sections_json, langlinks_json, saved, last_page, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, article.display_title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 4, article.html.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 5, sec_json.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 6, ll_json.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st, 7, saved_flag);
        sqlite3_bind_int(st, 8, prev_page);
        sqlite3_bind_int64(st, 9, (sqlite3_int64)now);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }

    prune_caches();
}

void storage_set_article_saved(const std::string &lang, const std::string &title, bool saved)
{
    if (!g_db) return;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);
    const char *sql = "UPDATE articles SET saved = ?, updated_at = ? WHERE lang = ? AND title = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_int(st, 1, saved ? 1 : 0);
        sqlite3_bind_int64(st, 2, (sqlite3_int64)time(NULL));
        sqlite3_bind_text(st, 3, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 4, nt.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }

    if (!saved)
    {
        const char *del = "DELETE FROM saved_article_images WHERE lang = ? AND title = ?;";
        sqlite3_stmt *dst = NULL;
        if (sqlite3_prepare_v2(g_db, del, -1, &dst, NULL) == SQLITE_OK)
        {
            sqlite3_bind_text(dst, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(dst, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(dst);
            sqlite3_finalize(dst);
        }
    }
}

bool storage_is_article_saved(const std::string &lang, const std::string &title)
{
    if (!g_db) return false;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);
    const char *sql = "SELECT saved FROM articles WHERE lang = ? AND lower(title) = lower(?) LIMIT 1;";
    sqlite3_stmt *st = NULL;
    bool res = false;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
            res = (sqlite3_column_int(st, 0) != 0);
        sqlite3_finalize(st);
    }
    return res;
}

void storage_update_article_page(const std::string &lang, const std::string &title, int page)
{
    if (!g_db) return;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);
    const char *sql = "UPDATE articles SET last_page = ? WHERE lang = ? AND title = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_int(st, 1, page);
        sqlite3_bind_text(st, 2, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, nt.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
}

void storage_delete_saved_article(const std::string &lang, const std::string &title)
{
    storage_set_article_saved(lang, title, false);
}

std::vector<SavedArticleMeta> storage_list_saved_articles()
{
    std::vector<SavedArticleMeta> out;
    if (!g_db) return out;
    const char *sql =
        "SELECT lang, title, display_title, last_page, updated_at, saved "
        "FROM articles WHERE saved = 1 ORDER BY updated_at DESC;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        while (sqlite3_step(st) == SQLITE_ROW)
        {
            SavedArticleMeta m;
            m.lang = col_text(st, 0);
            m.title = col_text(st, 1);
            m.display_title = col_text(st, 2);
            m.last_page = sqlite3_column_int(st, 3);
            m.updated_at = (time_t)sqlite3_column_int64(st, 4);
            m.saved = (sqlite3_column_int(st, 5) != 0);
            out.push_back(m);
        }
        sqlite3_finalize(st);
    }
    return out;
}

void storage_add_history(const std::string &lang, const std::string &title, const std::string &display_title)
{
    if (!g_db || title.empty()) return;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);

    // Deduplicate previous entry for the same article
    {
        const char *del = "DELETE FROM history WHERE lang = ? AND title = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(g_db, del, -1, &st, NULL) == SQLITE_OK)
        {
            sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(st);
            sqlite3_finalize(st);
        }
    }

    const char *ins = "INSERT INTO history(lang, title, display_title, visited_at) VALUES(?, ?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, ins, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, display_title.empty() ? nt.c_str() : display_title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 4, (sqlite3_int64)time(NULL));
        sqlite3_step(st);
        sqlite3_finalize(st);
    }

    exec_sql(
        "DELETE FROM history WHERE id NOT IN ("
        "  SELECT id FROM history ORDER BY visited_at DESC LIMIT 120"
        ");"
    );
}

std::vector<HistoryItem> storage_list_history(int limit)
{
    std::vector<HistoryItem> out;
    if (!g_db) return out;
    const char *sql =
        "SELECT id, lang, title, display_title, visited_at "
        "FROM history ORDER BY visited_at DESC LIMIT ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_int(st, 1, limit);
        while (sqlite3_step(st) == SQLITE_ROW)
        {
            HistoryItem h;
            h.id = sqlite3_column_int(st, 0);
            h.lang = col_text(st, 1);
            h.title = col_text(st, 2);
            h.display_title = col_text(st, 3);
            h.visited_at = (time_t)sqlite3_column_int64(st, 4);
            out.push_back(h);
        }
        sqlite3_finalize(st);
    }
    return out;
}

void storage_clear_history()
{
    exec_sql("DELETE FROM history;");
}

bool storage_get_cached_image(const std::string &url, std::vector<uint8_t> &out_bytes)
{
    out_bytes.clear();
    if (!g_db || url.empty()) return false;
    const char *sql = "SELECT data FROM image_cache WHERE url = ? LIMIT 1;";
    sqlite3_stmt *st = NULL;
    bool found = false;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
        {
            const void *blob = sqlite3_column_blob(st, 0);
            int bytes = sqlite3_column_bytes(st, 0);
            if (blob && bytes > 0)
            {
                const uint8_t *p = (const uint8_t *)blob;
                out_bytes.assign(p, p + bytes);
                found = true;
            }
        }
        sqlite3_finalize(st);
    }
    return found;
}

bool storage_has_cached_image(const std::string &url)
{
    if (!g_db || url.empty()) return false;
    const char *sql = "SELECT 1 FROM image_cache WHERE url = ? LIMIT 1;";
    sqlite3_stmt *st = NULL;
    bool found = false;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
            found = true;
        sqlite3_finalize(st);
    }
    return found;
}

void storage_put_cached_image(const std::string &url, const std::vector<uint8_t> &bytes)
{
    if (!g_db || url.empty() || bytes.empty()) return;
    const char *sql = "INSERT OR REPLACE INTO image_cache(url, data, updated_at) VALUES(?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_blob(st, 2, bytes.data(), (int)bytes.size(), SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 3, (sqlite3_int64)time(NULL));
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
}

void storage_set_saved_article_images(const std::string &lang, const std::string &title,
                                      const std::vector<std::string> &urls)
{
    if (!g_db || title.empty()) return;
    std::string lc = sanitize_lang_code(lang);
    std::string nt = normalize_wiki_title(title);

    exec_sql("BEGIN TRANSACTION;");
    {
        const char *del = "DELETE FROM saved_article_images WHERE lang = ? AND title = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(g_db, del, -1, &st, NULL) == SQLITE_OK)
        {
            sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(st);
            sqlite3_finalize(st);
        }
    }

    if (!urls.empty())
    {
        const char *ins = "INSERT OR IGNORE INTO saved_article_images(lang, title, url) VALUES(?, ?, ?);";
        for (size_t i = 0; i < urls.size(); i++)
        {
            if (urls[i].empty()) continue;
            sqlite3_stmt *row_st = NULL;
            if (sqlite3_prepare_v2(g_db, ins, -1, &row_st, NULL) == SQLITE_OK)
            {
                sqlite3_bind_text(row_st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(row_st, 2, nt.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(row_st, 3, urls[i].c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(row_st);
                sqlite3_finalize(row_st);
            }
        }
    }
    exec_sql("COMMIT;");
}

bool storage_get_discovery_cache(const std::string &lang, const std::string &date_key, std::string &out_json)
{
    out_json.clear();
    if (!g_db || date_key.empty()) return false;
    std::string lc = sanitize_lang_code(lang);
    const char *sql = "SELECT json FROM discovery_cache WHERE lang = ? AND date_key = ? LIMIT 1;";
    sqlite3_stmt *st = NULL;
    bool ok = false;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, date_key.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW)
        {
            out_json = col_text(st, 0);
            ok = !out_json.empty();
        }
        sqlite3_finalize(st);
    }
    return ok;
}

void storage_put_discovery_cache(const std::string &lang, const std::string &date_key, const std::string &json)
{
    if (!g_db || date_key.empty() || json.empty()) return;
    std::string lc = sanitize_lang_code(lang);
    const char *sql = "INSERT OR REPLACE INTO discovery_cache(lang, date_key, json) VALUES(?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
    {
        sqlite3_bind_text(st, 1, lc.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, date_key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, json.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
}

void storage_clear_unsaved_cache()
{
    exec_sql("DELETE FROM articles WHERE saved = 0;");
    exec_sql("DELETE FROM image_cache WHERE url NOT IN (SELECT DISTINCT url FROM saved_article_images);");
    exec_sql("DELETE FROM discovery_cache;");
}
