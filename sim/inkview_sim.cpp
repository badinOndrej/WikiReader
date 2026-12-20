#include "inkview.h"
#include "sqlite3.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// ============================================================================
// Runtime SQLite3 Loader (uses system libsqlite3.so.0 without needing -devel)
// ============================================================================
namespace
{
struct SqliteApi
{
    void *handle = NULL;
    int (*open)(const char *, sqlite3 **) = NULL;
    int (*close)(sqlite3 *) = NULL;
    const char *(*errmsg)(sqlite3 *) = NULL;
    int (*exec)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **) = NULL;
    void (*free_fn)(void *) = NULL;
    int (*prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **) = NULL;
    int (*step)(sqlite3_stmt *) = NULL;
    int (*finalize)(sqlite3_stmt *) = NULL;
    int (*column_int)(sqlite3_stmt *, int) = NULL;
    sqlite3_int64 (*column_int64)(sqlite3_stmt *, int) = NULL;
    const unsigned char *(*column_text)(sqlite3_stmt *, int) = NULL;
    const void *(*column_blob)(sqlite3_stmt *, int) = NULL;
    int (*column_bytes)(sqlite3_stmt *, int) = NULL;
    int (*bind_text)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type) = NULL;
    int (*bind_blob)(sqlite3_stmt *, int, const void *, int, sqlite3_destructor_type) = NULL;
    int (*bind_int)(sqlite3_stmt *, int, int) = NULL;
    int (*bind_int64)(sqlite3_stmt *, int, sqlite3_int64) = NULL;
    sqlite3_int64 (*last_insert_rowid)(sqlite3 *) = NULL;

    bool init()
    {
        if (handle) return true;
        const char *libs[] = {"libsqlite3.so.0", "libsqlite3.so", "/usr/lib64/libsqlite3.so.0", "/usr/lib/x86_64-linux-gnu/libsqlite3.so.0"};
        for (size_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++)
        {
            handle = dlopen(libs[i], RTLD_LAZY);
            if (handle) break;
        }
        if (!handle)
        {
            fprintf(stderr, "[sim] Could not load libsqlite3: %s\n", dlerror());
            return false;
        }

        open = (int (*)(const char *, sqlite3 **))dlsym(handle, "sqlite3_open");
        close = (int (*)(sqlite3 *))dlsym(handle, "sqlite3_close");
        errmsg = (const char *(*)(sqlite3 *))dlsym(handle, "sqlite3_errmsg");
        exec = (int (*)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **))dlsym(handle, "sqlite3_exec");
        free_fn = (void (*)(void *))dlsym(handle, "sqlite3_free");
        prepare_v2 = (int (*)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **))dlsym(handle, "sqlite3_prepare_v2");
        step = (int (*)(sqlite3_stmt *))dlsym(handle, "sqlite3_step");
        finalize = (int (*)(sqlite3_stmt *))dlsym(handle, "sqlite3_finalize");
        column_int = (int (*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_int");
        column_int64 = (sqlite3_int64 (*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_int64");
        column_text = (const unsigned char *(*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_text");
        column_blob = (const void *(*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_blob");
        column_bytes = (int (*)(sqlite3_stmt *, int))dlsym(handle, "sqlite3_column_bytes");
        bind_text = (int (*)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type))dlsym(handle, "sqlite3_bind_text");
        bind_blob = (int (*)(sqlite3_stmt *, int, const void *, int, sqlite3_destructor_type))dlsym(handle, "sqlite3_bind_blob");
        bind_int = (int (*)(sqlite3_stmt *, int, int))dlsym(handle, "sqlite3_bind_int");
        bind_int64 = (int (*)(sqlite3_stmt *, int, sqlite3_int64))dlsym(handle, "sqlite3_bind_int64");
        last_insert_rowid = (sqlite3_int64 (*)(sqlite3 *))dlsym(handle, "sqlite3_last_insert_rowid");

        return open && close && exec && prepare_v2 && step && finalize;
    }
};

SqliteApi g_sql;
} // namespace

extern "C" {
int sqlite3_open(const char *filename, sqlite3 **ppDb) { return g_sql.init() ? g_sql.open(filename, ppDb) : 1; }
int sqlite3_close(sqlite3 *db) { return g_sql.close ? g_sql.close(db) : 0; }
const char *sqlite3_errmsg(sqlite3 *db) { return g_sql.errmsg ? g_sql.errmsg(db) : "sqlite3 unavailable"; }
int sqlite3_exec(sqlite3 *db, const char *sql, int (*cb)(void *, int, char **, char **), void *arg, char **errmsg) {
    return g_sql.exec ? g_sql.exec(db, sql, cb, arg, errmsg) : 1;
}
void sqlite3_free(void *p) { if (g_sql.free_fn) g_sql.free_fn(p); }
int sqlite3_prepare_v2(sqlite3 *db, const char *zSql, int nByte, sqlite3_stmt **ppStmt, const char **pzTail) {
    return g_sql.prepare_v2 ? g_sql.prepare_v2(db, zSql, nByte, ppStmt, pzTail) : 1;
}
int sqlite3_step(sqlite3_stmt *stmt) { return g_sql.step ? g_sql.step(stmt) : SQLITE_DONE; }
int sqlite3_finalize(sqlite3_stmt *stmt) { return g_sql.finalize ? g_sql.finalize(stmt) : 0; }
int sqlite3_column_int(sqlite3_stmt *stmt, int iCol) { return g_sql.column_int ? g_sql.column_int(stmt, iCol) : 0; }
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt *stmt, int iCol) { return g_sql.column_int64 ? g_sql.column_int64(stmt, iCol) : 0; }
const unsigned char *sqlite3_column_text(sqlite3_stmt *stmt, int iCol) { return g_sql.column_text ? g_sql.column_text(stmt, iCol) : NULL; }
const void *sqlite3_column_blob(sqlite3_stmt *stmt, int iCol) { return g_sql.column_blob ? g_sql.column_blob(stmt, iCol) : NULL; }
int sqlite3_column_bytes(sqlite3_stmt *stmt, int iCol) { return g_sql.column_bytes ? g_sql.column_bytes(stmt, iCol) : 0; }
int sqlite3_bind_text(sqlite3_stmt *stmt, int idx, const char *val, int n, sqlite3_destructor_type d) {
    return g_sql.bind_text ? g_sql.bind_text(stmt, idx, val, n, d) : 1;
}
int sqlite3_bind_blob(sqlite3_stmt *stmt, int idx, const void *val, int n, sqlite3_destructor_type d) {
    return g_sql.bind_blob ? g_sql.bind_blob(stmt, idx, val, n, d) : 1;
}
int sqlite3_bind_int(sqlite3_stmt *stmt, int idx, int val) { return g_sql.bind_int ? g_sql.bind_int(stmt, idx, val) : 1; }
int sqlite3_bind_int64(sqlite3_stmt *stmt, int idx, sqlite3_int64 val) { return g_sql.bind_int64 ? g_sql.bind_int64(stmt, idx, val) : 1; }
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3 *db) { return g_sql.last_insert_rowid ? g_sql.last_insert_rowid(db) : 0; }
} // extern "C"

// ============================================================================
// InkView Simulator State & Rendering
// ============================================================================
struct ifont_s
{
    TTF_Font *ttf;
    int size;
    int aa;
};

namespace
{
int g_base_w = 1072;
int g_base_h = 1448;
int g_screen_dpi = 300;
int g_screen_w = 1072;
int g_screen_h = 1448;
int g_orientation = ROTATE0;
SDL_Window *g_window = NULL;
SDL_Renderer *g_renderer = NULL;
SDL_Texture *g_texture = NULL;

std::vector<unsigned char> g_fb;
std::vector<unsigned char> g_present;
icanvas g_screen_canvas;
icanvas *g_active_canvas = &g_screen_canvas;

ifont *g_cur_font = NULL;
int g_cur_color = BLACK;
bool g_running = true;
bool g_needs_present = true;

void resize_sim_framebuffer(int new_w, int new_h)
{
    if (new_w == g_screen_w && new_h == g_screen_h && !g_fb.empty())
        return;

    g_screen_w = new_w;
    g_screen_h = new_h;
    g_fb.assign((size_t)g_screen_w * (size_t)g_screen_h * 3, 255);
    g_present = g_fb;

    g_screen_canvas.width = g_screen_w;
    g_screen_canvas.height = g_screen_h;
    g_screen_canvas.scanline = g_screen_w * 3;
    g_screen_canvas.depth = 24;
    g_screen_canvas.clipx1 = 0;
    g_screen_canvas.clipy1 = 0;
    g_screen_canvas.clipx2 = g_screen_w - 1;
    g_screen_canvas.clipy2 = g_screen_h - 1;
    g_screen_canvas.addr = g_fb.data();
    g_active_canvas = &g_screen_canvas;

    if (g_renderer)
    {
        if (g_texture) SDL_DestroyTexture(g_texture);
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB24,
                                      SDL_TEXTUREACCESS_STREAMING, g_screen_w, g_screen_h);
    }
    if (g_window)
    {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(g_window, &ww, &wh);
        // Swap window dimensions so desktop preview fits the rotated aspect nicely
        if ((new_w > new_h && ww < wh) || (new_w < new_h && ww > wh))
            SDL_SetWindowSize(g_window, wh, ww);
    }
    g_needs_present = true;
}

iv_netinfo g_netinfo = {1, "Desktop"};

struct TimerEntry
{
    iv_timerproc proc;
    Uint64 due_ms;
};
std::map<std::string, TimerEntry> g_timers;

struct ToastState
{
    bool active = false;
    std::string title;
    std::string text;
    Uint64 expire_ms = 0;
};
ToastState g_toast;

ifont *g_ui_font_bold = NULL;
ifont *g_ui_font_reg = NULL;
ifont *g_ui_font_small = NULL;

static inline void put_px(icanvas *c, int x, int y, int color)
{
    if (!c || !c->addr) return;
    if (x < c->clipx1 || x > c->clipx2 || y < c->clipy1 || y > c->clipy2) return;
    unsigned char *p = c->addr + (size_t)y * (size_t)c->scanline + (size_t)x * 3;
    p[0] = (unsigned char)((color >> 16) & 0xFF);
    p[1] = (unsigned char)((color >> 8) & 0xFF);
    p[2] = (unsigned char)(color & 0xFF);
}

static inline void blend_px(icanvas *c, int x, int y, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    if (!c || !c->addr || a == 0) return;
    if (x < c->clipx1 || x > c->clipx2 || y < c->clipy1 || y > c->clipy2) return;
    unsigned char *p = c->addr + (size_t)y * (size_t)c->scanline + (size_t)x * 3;
    if (a == 255)
    {
        p[0] = r; p[1] = g; p[2] = b;
    }
    else
    {
        unsigned int inv = 255 - a;
        p[0] = (unsigned char)((r * a + p[0] * inv) / 255);
        p[1] = (unsigned char)((g * a + p[1] * inv) / 255);
        p[2] = (unsigned char)((b * a + p[2] * inv) / 255);
    }
}

SDL_Rect compute_viewport()
{
    int win_w = 536, win_h = 724;
    if (g_renderer)
        SDL_GetRendererOutputSize(g_renderer, &win_w, &win_h);
    double scale = std::min((double)win_w / (double)g_screen_w, (double)win_h / (double)g_screen_h);
    int dw = (int)std::lround(g_screen_w * scale);
    int dh = (int)std::lround(g_screen_h * scale);
    SDL_Rect rc = {(win_w - dw) / 2, (win_h - dh) / 2, dw, dh};
    return rc;
}

bool map_window_to_screen(int wx, int wy, int &sx, int &sy)
{
    SDL_Rect vp = compute_viewport();
    if (vp.w <= 0 || vp.h <= 0) return false;
    int ww = 0, wh = 0, rw = 0, rh = 0;
    SDL_GetWindowSize(g_window, &ww, &wh);
    SDL_GetRendererOutputSize(g_renderer, &rw, &rh);
    double dpr_x = (ww > 0) ? (double)rw / (double)ww : 1.0;
    double dpr_y = (wh > 0) ? (double)rh / (double)wh : 1.0;
    double rx = wx * dpr_x;
    double ry = wy * dpr_y;

    sx = (int)std::floor(((rx - vp.x) / (double)vp.w) * g_screen_w);
    sy = (int)std::floor(((ry - vp.y) / (double)vp.h) * g_screen_h);
    if (sx < 0) sx = 0;
    if (sx >= g_screen_w) sx = g_screen_w - 1;
    if (sy < 0) sy = 0;
    if (sy >= g_screen_h) sy = g_screen_h - 1;
    return true;
}

void copy_fb_rect_to_present(int x, int y, int w, int h)
{
    if (g_fb.empty() || g_present.empty()) return;
    int x1 = std::max(0, x);
    int y1 = std::max(0, y);
    int x2 = std::min(g_screen_w, x + w);
    int y2 = std::min(g_screen_h, y + h);
    if (x2 <= x1 || y2 <= y1) return;
    size_t row_bytes = (size_t)(x2 - x1) * 3;
    for (int yy = y1; yy < y2; yy++)
    {
        size_t off = (size_t)yy * (size_t)g_screen_w * 3 + (size_t)x1 * 3;
        memcpy(&g_present[off], &g_fb[off], row_bytes);
    }
    g_needs_present = true;
}

void render_buffer_to_window(const std::vector<unsigned char> &buf)
{
    if (!g_renderer || !g_texture) return;
    SDL_UpdateTexture(g_texture, NULL, buf.data(), g_screen_w * 3);
    SDL_SetRenderDrawColor(g_renderer, 34, 34, 34, 255);
    SDL_RenderClear(g_renderer);
    SDL_Rect vp = compute_viewport();
    SDL_RenderCopy(g_renderer, g_texture, NULL, &vp);
    SDL_RenderPresent(g_renderer);
}

void draw_modal_backdrop(std::vector<unsigned char> &overlay)
{
    overlay = g_present;
    for (size_t i = 0; i < overlay.size(); i++)
        overlay[i] = (unsigned char)((int)overlay[i] * 55 / 100);
}

void present_frame()
{
    if (!g_renderer || !g_texture) return;

    if (g_toast.active && SDL_GetTicks64() >= g_toast.expire_ms)
    {
        g_toast.active = false;
        g_needs_present = true;
    }

    if (!g_toast.active)
    {
        render_buffer_to_window(g_present);
        g_needs_present = false;
        return;
    }

    std::vector<unsigned char> tmp = g_present;
    icanvas c = g_screen_canvas;
    c.addr = tmp.data();
    icanvas *prev_c = g_active_canvas;
    ifont *prev_f = g_cur_font;
    int prev_col = g_cur_color;
    g_active_canvas = &c;

    int box_w = std::min(g_screen_w - 80, 760);
    int box_h = 140;
    int bx = (g_screen_w - box_w) / 2;
    int by = g_screen_h - box_h - 140;

    FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
    FillArea(bx, by, box_w, box_h, WHITE);
    if (g_ui_font_bold)
    {
        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 24, by + 18, box_w - 48, 32, g_toast.title.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    }
    if (g_ui_font_small)
    {
        SetFont(g_ui_font_small, 0x00444444);
        DrawTextRect(bx + 24, by + 58, box_w - 48, 64, g_toast.text.c_str(), ALIGN_LEFT | VALIGN_TOP);
    }

    g_active_canvas = prev_c;
    g_cur_font = prev_f;
    g_cur_color = prev_col;

    render_buffer_to_window(tmp);
    g_needs_present = false;
}

std::string find_font_file(const char *name)
{
    bool dejavu = (name && strstr(name, "DejaVu") != NULL);
    bool serif  = (name && strstr(name, "Serif") != NULL);
    bool mono   = (name && strstr(name, "Mono") != NULL);
    bool bold   = (name && strstr(name, "Bold") != NULL);
    bool italic = (name && (strstr(name, "Italic") != NULL || strstr(name, "Oblique") != NULL));

    std::vector<std::string> candidates;
    if (dejavu && mono)
    {
        candidates.push_back("/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf");
        candidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf");
        candidates.push_back("/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf");
    }
    else if (dejavu)
    {
        candidates.push_back("/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf");
        candidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    }
    else if (mono)
    {
        candidates.push_back("/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf");
        candidates.push_back("/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf");
    }
    else if (serif)
    {
        if (bold && italic)
        {
            candidates.push_back("/usr/share/fonts/liberation-serif-fonts/LiberationSerif-BoldItalic.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSerif-BoldItalic.ttf");
        }
        else if (bold)
        {
            candidates.push_back("/usr/share/fonts/liberation-serif-fonts/LiberationSerif-Bold.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf");
        }
        else if (italic)
        {
            candidates.push_back("/usr/share/fonts/liberation-serif-fonts/LiberationSerif-Italic.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf");
        }
        candidates.push_back("/usr/share/fonts/liberation-serif-fonts/LiberationSerif-Regular.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf");
    }
    else
    {
        if (bold && italic)
        {
            candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-BoldItalic.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf");
        }
        else if (bold)
        {
            candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf");
        }
        else if (italic)
        {
            candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Italic.ttf");
            candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf");
        }
        candidates.push_back("/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf");
        candidates.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    }

    candidates.push_back("/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf");
    candidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");

    for (size_t i = 0; i < candidates.size(); i++)
    {
        if (access(candidates[i].c_str(), R_OK) == 0)
            return candidates[i];
    }
    return "";
}

void pop_utf8_char(std::string &s)
{
    while (!s.empty())
    {
        unsigned char c = (unsigned char)s.back();
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;
    }
}

void blit_ttf_surface(icanvas *c, SDL_Surface *surf, int dx, int dy, int clip_x1, int clip_y1, int clip_x2, int clip_y2)
{
    if (!surf || !c) return;
    SDL_Surface *rgba = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
    if (!rgba) return;

    const unsigned char *pixels = (const unsigned char *)rgba->pixels;
    for (int row = 0; row < rgba->h; row++)
    {
        int yy = dy + row;
        if (yy < clip_y1 || yy > clip_y2) continue;
        const unsigned char *src = pixels + row * rgba->pitch;
        for (int col = 0; col < rgba->w; col++)
        {
            int xx = dx + col;
            if (xx < clip_x1 || xx > clip_x2) continue;
            unsigned char r = src[col * 4 + 0];
            unsigned char g = src[col * 4 + 1];
            unsigned char b = src[col * 4 + 2];
            unsigned char a = src[col * 4 + 3];
            if (a > 0)
                blend_px(c, xx, yy, r, g, b, a);
        }
    }
    SDL_FreeSurface(rgba);
}

void mkdir_p(const std::string &path)
{
    if (path.empty()) return;
    std::string cur;
    for (size_t i = 0; i < path.size(); i++)
    {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1)
            mkdir(cur.c_str(), 0777);
    }
    mkdir(cur.c_str(), 0777);
}
} // namespace

// ============================================================================
// InkView Public C API Implementation
// ============================================================================
extern "C" {

int ScreenWidth(void) { return g_screen_w; }
int ScreenHeight(void) { return g_screen_h; }
int get_screen_dpi(void) { return g_screen_dpi; }
int GetOrientation(void) { return g_orientation; }

void SetOrientation(int n)
{
    if (n < 0 || n > 3) return;
    g_orientation = n;
    bool landscape = (n == ROTATE90 || n == ROTATE270);
    int nw = landscape ? g_base_h : g_base_w;
    int nh = landscape ? g_base_w : g_base_h;
    resize_sim_framebuffer(nw, nh);
}

static int g_sim_panel_type = PANEL_DISABLED;
static int g_sim_in_a2 = 0;

void SetCurrentApplicationAttribute(APPLICATION_ATTRIBUTE, int) {}

void SetPanelType(int type)
{
    g_sim_panel_type = type;
}

int PanelHeight(void)
{
    if (g_sim_panel_type == PANEL_DISABLED) return 0;
    return 36;
}

int PanelHeightFBOffset(void)
{
    if (g_sim_panel_type & PANEL_NO_FB_OFFSET) return 0;
    return PanelHeight();
}

int DrawPanel(const ibitmap *, const char *, const char *, int)
{
    return 0;
}

void ClearScreen(void)
{
    FillArea(0, 0, g_screen_w, g_screen_h, WHITE);
}

void FullUpdate(void)
{
    g_sim_in_a2 = 0;
    copy_fb_rect_to_present(0, 0, g_screen_w, g_screen_h);
    present_frame();
}

void SoftUpdate(void)
{
    copy_fb_rect_to_present(0, 0, g_screen_w, g_screen_h);
    present_frame();
}

void PartialUpdate(int x, int y, int w, int h)
{
    copy_fb_rect_to_present(x, y, w, h);
    present_frame();
}

void DynamicUpdate(int x, int y, int w, int h)
{
    PartialUpdate(x, y, w, h);
}

void DynamicUpdateA2(int x, int y, int w, int h)
{
    g_sim_in_a2 = 1;
    PartialUpdate(x, y, w, h);
}

void ExitUpdateA2(void)
{
    if (!g_sim_in_a2) return;
    g_sim_in_a2 = 0;
    FullUpdate();
}

int IsInA2Update(void)
{
    return g_sim_in_a2;
}

void CloseApp(void)
{
    g_running = false;
}

ifont *OpenFont(const char *name, int size, int aa)
{
    std::string path = find_font_file(name);
    if (path.empty()) return NULL;
    TTF_Font *ttf = TTF_OpenFont(path.c_str(), size > 4 ? size : 16);
    if (!ttf) return NULL;
    ifont *f = (ifont *)calloc(1, sizeof(ifont));
    f->ttf = ttf;
    f->size = size;
    f->aa = aa;
    return f;
}

void CloseFont(ifont *f)
{
    if (!f) return;
    if (f->ttf) TTF_CloseFont(f->ttf);
    free(f);
}

void SetFont(ifont *f, int color)
{
    g_cur_font = f;
    g_cur_color = color;
}

void FillArea(int x, int y, int w, int h, int color)
{
    icanvas *c = g_active_canvas;
    if (!c || !c->addr || w <= 0 || h <= 0) return;
    int x1 = std::max(c->clipx1, x);
    int y1 = std::max(c->clipy1, y);
    int x2 = std::min(c->clipx2 + 1, x + w);
    int y2 = std::min(c->clipy2 + 1, y + h);
    if (x2 <= x1 || y2 <= y1) return;

    unsigned char r = (unsigned char)((color >> 16) & 0xFF);
    unsigned char g = (unsigned char)((color >> 8) & 0xFF);
    unsigned char b = (unsigned char)(color & 0xFF);

    for (int yy = y1; yy < y2; yy++)
    {
        unsigned char *p = c->addr + (size_t)yy * (size_t)c->scanline + (size_t)x1 * 3;
        for (int xx = x1; xx < x2; xx++)
        {
            p[0] = r; p[1] = g; p[2] = b;
            p += 3;
        }
    }
}

void DrawRect(int x, int y, int w, int h, int color)
{
    if (w <= 0 || h <= 0) return;
    FillArea(x, y, w, 1, color);
    FillArea(x, y + h - 1, w, 1, color);
    FillArea(x, y, 1, h, color);
    FillArea(x + w - 1, y, 1, h, color);
}

void DrawLine(int x1, int y1, int x2, int y2, int color)
{
    icanvas *c = g_active_canvas;
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    int err = dx + dy;
    while (true)
    {
        put_px(c, x1, y1, color);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x1 += sx; }
        if (e2 <= dx) { err += dx; y1 += sy; }
    }
}

int StringWidth(const char *s)
{
    if (!g_cur_font || !g_cur_font->ttf || !s || !s[0]) return 0;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(g_cur_font->ttf, s, &w, &h) != 0) return 0;
    return w;
}

void DrawString(int x, int y, const char *s)
{
    if (!g_cur_font || !g_cur_font->ttf || !s || !s[0] || !g_active_canvas) return;
    SDL_Color fg = {
        (Uint8)((g_cur_color >> 16) & 0xFF),
        (Uint8)((g_cur_color >> 8) & 0xFF),
        (Uint8)(g_cur_color & 0xFF),
        255
    };
    SDL_Surface *surf = TTF_RenderUTF8_Blended(g_cur_font->ttf, s, fg);
    if (!surf) return;
    blit_ttf_surface(g_active_canvas, surf, x, y,
                     g_active_canvas->clipx1, g_active_canvas->clipy1,
                     g_active_canvas->clipx2, g_active_canvas->clipy2);
    SDL_FreeSurface(surf);
}

char *DrawTextRect(int x, int y, int w, int h, const char *s, int flags)
{
    if (!g_cur_font || !g_cur_font->ttf || !s || !s[0] || w <= 0 || h <= 0)
        return NULL;

    TTF_Font *ttf = g_cur_font->ttf;
    SDL_Color fg = {
        (Uint8)((g_cur_color >> 16) & 0xFF),
        (Uint8)((g_cur_color >> 8) & 0xFF),
        (Uint8)(g_cur_color & 0xFF),
        255
    };

    int line_skip = TTF_FontLineSkip(ttf);
    if (line_skip < 10) line_skip = g_cur_font->size + 4;
    int max_lines = std::max(1, h / line_skip);
    bool single_line = (max_lines == 1) || ((flags & VALIGN_MIDDLE) != 0 && strchr(s, '\n') == NULL && h < line_skip * 2);

    std::vector<std::string> lines;
    if (single_line)
    {
        std::string line(s);
        int tw = 0, th = 0;
        TTF_SizeUTF8(ttf, line.c_str(), &tw, &th);
        if ((flags & DOTS) && tw > w)
        {
            while (!line.empty())
            {
                pop_utf8_char(line);
                std::string cand = line + "...";
                TTF_SizeUTF8(ttf, cand.c_str(), &tw, &th);
                if (tw <= w) { line = cand; break; }
            }
        }
        lines.push_back(line);
    }
    else
    {
        // Split on explicit newlines, then word-wrap each paragraph
        const char *p = s;
        while (*p && (int)lines.size() < max_lines)
        {
            const char *nl = strchr(p, '\n');
            std::string para = nl ? std::string(p, (size_t)(nl - p)) : std::string(p);
            p = nl ? (nl + 1) : (p + strlen(p));

            if (para.empty())
            {
                lines.push_back("");
                continue;
            }

            std::string cur;
            size_t pos = 0;
            while (pos < para.size() && (int)lines.size() < max_lines)
            {
                while (pos < para.size() && para[pos] == ' ') pos++;
                if (pos >= para.size()) break;
                size_t start = pos;
                while (pos < para.size() && para[pos] != ' ') pos++;
                std::string word = para.substr(start, pos - start);
                std::string cand = cur.empty() ? word : (cur + " " + word);
                int tw = 0, th = 0;
                TTF_SizeUTF8(ttf, cand.c_str(), &tw, &th);
                if (tw <= w || cur.empty())
                {
                    cur = cand;
                }
                else
                {
                    lines.push_back(cur);
                    cur = word;
                }
            }
            if (!cur.empty() && (int)lines.size() < max_lines)
                lines.push_back(cur);
        }

        if ((flags & DOTS) && !lines.empty() && (int)lines.size() == max_lines)
        {
            std::string &last = lines.back();
            int tw = 0, th = 0;
            TTF_SizeUTF8(ttf, last.c_str(), &tw, &th);
            if (tw > w)
            {
                while (!last.empty())
                {
                    pop_utf8_char(last);
                    std::string cand = last + "...";
                    TTF_SizeUTF8(ttf, cand.c_str(), &tw, &th);
                    if (tw <= w) { last = cand; break; }
                }
            }
        }
    }

    if (lines.empty()) return NULL;

    int total_h = (int)lines.size() * line_skip;
    int start_y = y;
    if (flags & VALIGN_MIDDLE)
        start_y = y + (h - total_h) / 2;
    else if (flags & VALIGN_BOTTOM)
        start_y = y + h - total_h;

    int cx1 = std::max(g_active_canvas->clipx1, x);
    int cy1 = std::max(g_active_canvas->clipy1, y);
    int cx2 = std::min(g_active_canvas->clipx2, x + w - 1);
    int cy2 = std::min(g_active_canvas->clipy2, y + h - 1);

    for (size_t i = 0; i < lines.size(); i++)
    {
        if (lines[i].empty()) continue;
        SDL_Surface *surf = TTF_RenderUTF8_Blended(ttf, lines[i].c_str(), fg);
        if (!surf) continue;

        int dx = x;
        if (flags & ALIGN_CENTER) dx = x + (w - surf->w) / 2;
        else if (flags & ALIGN_RIGHT) dx = x + w - surf->w;

        int dy = start_y + (int)i * line_skip;
        blit_ttf_surface(g_active_canvas, surf, dx, dy, cx1, cy1, cx2, cy2);
        SDL_FreeSurface(surf);
    }

    return NULL;
}

ibitmap *NewBitmap24(int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    size_t bytes = sizeof(ibitmap) + (size_t)w * (size_t)h * 3;
    ibitmap *b = (ibitmap *)calloc(1, bytes);
    if (!b) return NULL;
    b->width = w;
    b->height = h;
    b->depth = 24;
    b->scanline = w * 3;
    return b;
}

void adjustBitmapDefault(ibitmap *) {}

void DrawBitmapArea(int x, int y, const ibitmap *b, int bx, int by, int bw, int bh)
{
    if (!b || !g_active_canvas) return;
    for (int row = 0; row < bh; row++)
    {
        int sy = by + row;
        if (sy < 0 || sy >= b->height) continue;
        for (int col = 0; col < bw; col++)
        {
            int sx = bx + col;
            if (sx < 0 || sx >= b->width) continue;
            const unsigned char *p = b->data + (size_t)sy * (size_t)b->scanline + (size_t)sx * 3;
            int col24 = ((int)p[0] << 16) | ((int)p[1] << 8) | (int)p[2];
            put_px(g_active_canvas, x + col, y + row, col24);
        }
    }
}

void DrawBitmap(int x, int y, const ibitmap *b)
{
    if (!b) return;
    DrawBitmapArea(x, y, b, 0, 0, b->width, b->height);
}

icanvas *GetCanvas(void)
{
    return g_active_canvas;
}

void Message(int, const char *title, const char *text, int timeout)
{
    g_toast.active = true;
    g_toast.title = title ? title : "";
    g_toast.text = text ? text : "";
    g_toast.expire_ms = SDL_GetTicks64() + (Uint64)(timeout > 0 ? timeout : 2500);
    g_needs_present = true;
    present_frame();
}

int DialogSynchro(int, const char *title, const char *text, const char *b1, const char *b2, const char *b3)
{
    std::vector<const char *> btns;
    if (b1) btns.push_back(b1);
    if (b2) btns.push_back(b2);
    if (b3) btns.push_back(b3);
    if (btns.empty()) return 0;

    int box_w = std::min(g_screen_w - 100, 740);
    int box_h = 280;
    int bx = (g_screen_w - box_w) / 2;
    int by = (g_screen_h - box_h) / 2;
    int btn_h = 68;
    int btn_y = by + box_h - btn_h - 24;
    int gap = 16;
    int btn_w = (box_w - 48 - gap * ((int)btns.size() - 1)) / (int)btns.size();

    auto draw_dialog = [&]() {
        std::vector<unsigned char> overlay;
        draw_modal_backdrop(overlay);

        icanvas c = g_screen_canvas;
        c.addr = overlay.data();
        icanvas *prev_c = g_active_canvas;
        ifont *prev_f = g_cur_font;
        int prev_col = g_cur_color;
        g_active_canvas = &c;

        FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
        FillArea(bx, by, box_w, box_h, WHITE);

        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 28, by + 24, box_w - 56, 36, title ? title : "", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        SetFont(g_ui_font_reg, 0x00444444);
        DrawTextRect(bx + 28, by + 76, box_w - 56, 92, text ? text : "", ALIGN_LEFT | VALIGN_TOP);

        for (size_t i = 0; i < btns.size(); i++)
        {
            int x = bx + 24 + (int)i * (btn_w + gap);
            bool primary = (i == 0);
            FillArea(x, btn_y, btn_w, btn_h, primary ? BLACK : WHITE);
            DrawRect(x, btn_y, btn_w, btn_h, BLACK);
            SetFont(g_ui_font_bold, primary ? WHITE : BLACK);
            DrawTextRect(x, btn_y, btn_w, btn_h, btns[i], ALIGN_CENTER | VALIGN_MIDDLE);
        }

        g_active_canvas = prev_c;
        g_cur_font = prev_f;
        g_cur_color = prev_col;
        render_buffer_to_window(overlay);
    };

    draw_dialog();

    SDL_Event ev;
    while (g_running)
    {
        if (SDL_WaitEvent(&ev))
        {
            if (ev.type == SDL_QUIT) { g_running = false; return 0; }
            else if (ev.type == SDL_WINDOWEVENT) draw_dialog();
            else if (ev.type == SDL_KEYDOWN)
            {
                if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) return 1;
                if (ev.key.keysym.sym == SDLK_ESCAPE) return (int)btns.size() >= 2 ? 2 : 0;
            }
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT)
            {
                int sx = 0, sy = 0;
                map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                if (sy >= btn_y && sy < btn_y + btn_h)
                {
                    for (size_t i = 0; i < btns.size(); i++)
                    {
                        int x = bx + 24 + (int)i * (btn_w + gap);
                        if (sx >= x && sx < x + btn_w)
                        {
                            present_frame();
                            return (int)i + 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler cb)
{
    std::string text = buffer ? buffer : "";
    bool numeric_only = (flags == KBD_NUMERIC);
    int box_w = std::min(g_screen_w - 80, 780);
    int box_h = 280;
    int bx = (g_screen_w - box_w) / 2;
    int by = (g_screen_h - box_h) / 2 - 80;
    int input_x = bx + 28, input_y = by + 84, input_w = box_w - 56, input_h = 64;
    int btn_h = 64, btn_y = by + box_h - btn_h - 24;
    int gap = 16;
    int btn_w = (box_w - 56 - gap) / 2;
    int cancel_x = bx + 28;
    int ok_x = cancel_x + btn_w + gap;

    auto draw_kbd = [&]() {
        std::vector<unsigned char> overlay;
        draw_modal_backdrop(overlay);

        icanvas c = g_screen_canvas;
        c.addr = overlay.data();
        icanvas *prev_c = g_active_canvas;
        ifont *prev_f = g_cur_font;
        int prev_col = g_cur_color;
        g_active_canvas = &c;

        FillArea(bx - 2, by - 2, box_w + 4, box_h + 4, 0x00222222);
        FillArea(bx, by, box_w, box_h, WHITE);

        SetFont(g_ui_font_bold, BLACK);
        DrawTextRect(bx + 28, by + 24, box_w - 56, 36, title ? title : "Enter text", ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        FillArea(input_x, input_y, input_w, input_h, 0x00F6F6F6);
        DrawRect(input_x, input_y, input_w, input_h, BLACK);
        DrawRect(input_x + 1, input_y + 1, input_w - 2, input_h - 2, BLACK);
        std::string shown = text + "|";
        SetFont(g_ui_font_reg, BLACK);
        DrawTextRect(input_x + 16, input_y, input_w - 32, input_h, shown.c_str(), ALIGN_LEFT | VALIGN_MIDDLE | DOTS);

        FillArea(cancel_x, btn_y, btn_w, btn_h, WHITE);
        DrawRect(cancel_x, btn_y, btn_w, btn_h, 0x00444444);
        SetFont(g_ui_font_reg, BLACK);
        DrawTextRect(cancel_x, btn_y, btn_w, btn_h, "Cancel", ALIGN_CENTER | VALIGN_MIDDLE);

        FillArea(ok_x, btn_y, btn_w, btn_h, BLACK);
        SetFont(g_ui_font_bold, WHITE);
        DrawTextRect(ok_x, btn_y, btn_w, btn_h, "Confirm", ALIGN_CENTER | VALIGN_MIDDLE);

        g_active_canvas = prev_c;
        g_cur_font = prev_f;
        g_cur_color = prev_col;
        render_buffer_to_window(overlay);
    };

    SDL_StartTextInput();
    draw_kbd();

    bool confirmed = false;
    bool done = false;
    SDL_Event ev;
    while (g_running && !done)
    {
        if (SDL_WaitEvent(&ev))
        {
            if (ev.type == SDL_QUIT) { g_running = false; break; }
            else if (ev.type == SDL_WINDOWEVENT) draw_kbd();
            else if (ev.type == SDL_TEXTINPUT)
            {
                std::string chunk = ev.text.text;
                if (numeric_only)
                {
                    std::string digits;
                    for (size_t i = 0; i < chunk.size(); i++)
                    {
                        if (chunk[i] >= '0' && chunk[i] <= '9')
                            digits.push_back(chunk[i]);
                    }
                    chunk.swap(digits);
                }
                if (!chunk.empty() && (int)(text.size() + chunk.size()) < maxlen)
                {
                    text += chunk;
                    draw_kbd();
                }
            }
            else if (ev.type == SDL_KEYDOWN)
            {
                if (ev.key.keysym.sym == SDLK_BACKSPACE && !text.empty())
                {
                    pop_utf8_char(text);
                    draw_kbd();
                }
                else if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER)
                {
                    confirmed = true;
                    done = true;
                }
                else if (ev.key.keysym.sym == SDLK_ESCAPE)
                {
                    confirmed = false;
                    done = true;
                }
                else if (ev.key.keysym.sym == SDLK_u && (ev.key.keysym.mod & KMOD_CTRL))
                {
                    text.clear();
                    draw_kbd();
                }
            }
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT)
            {
                int sx = 0, sy = 0;
                map_window_to_screen(ev.button.x, ev.button.y, sx, sy);
                if (sy >= btn_y && sy < btn_y + btn_h)
                {
                    if (sx >= ok_x && sx < ok_x + btn_w) { confirmed = true; done = true; }
                    else if (sx >= cancel_x && sx < cancel_x + btn_w) { confirmed = false; done = true; }
                }
            }
        }
    }

    SDL_StopTextInput();
    present_frame();

    if (confirmed && buffer && maxlen > 0)
    {
        strncpy(buffer, text.c_str(), (size_t)maxlen);
        buffer[maxlen] = '\0';
        if (cb) cb(buffer);
    }
    else
    {
        if (cb) cb(NULL);
    }
}

iv_netinfo *NetInfo(void) { return &g_netinfo; }
int NetConnect2(const char *, bool) { return NET_OK; }
const char *NetError(int) { return "OK"; }

void OpenNetworkInfo(void)
{
    Message(ICON_INFORMATION, "Network", "Connected (Desktop Simulator)", 1800);
}

void OpenControlPanel(control_panel *)
{
    Message(ICON_INFORMATION, "Control Panel", "Opens PocketBook Quick Settings on device.", 1800);
}

int GetBatteryPower(void)
{
    const char *paths[] = {
        "/sys/class/power_supply/BAT0/capacity",
        "/sys/class/power_supply/BAT1/capacity"
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
    {
        FILE *f = fopen(paths[i], "r");
        if (f)
        {
            int pct = 85;
            if (fscanf(f, "%d", &pct) == 1)
            {
                fclose(f);
                if (pct < 0) pct = 0;
                if (pct > 100) pct = 100;
                return pct;
            }
            fclose(f);
        }
    }
    return 85;
}

int IsCharging(void)
{
    const char *paths[] = {
        "/sys/class/power_supply/BAT0/status",
        "/sys/class/power_supply/BAT1/status"
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
    {
        FILE *f = fopen(paths[i], "r");
        if (f)
        {
            char buf[32] = {0};
            if (fgets(buf, sizeof(buf), f))
            {
                fclose(f);
                return (strncmp(buf, "Charging", 8) == 0) ? 1 : 0;
            }
            fclose(f);
        }
    }
    return 0;
}

void SetWeakTimer(const char *name, iv_timerproc proc, int ms)
{
    if (!name || !proc) return;
    TimerEntry te;
    te.proc = proc;
    te.due_ms = SDL_GetTicks64() + (Uint64)(ms > 0 ? ms : 1);
    g_timers[name] = te;
}

void ClearTimer(iv_timerproc proc)
{
    for (std::map<std::string, TimerEntry>::iterator it = g_timers.begin(); it != g_timers.end(); )
    {
        if (it->second.proc == proc)
            it = g_timers.erase(it);
        else
            ++it;
    }
}

int iv_mkdir(const char *path, int)
{
    if (!path) return -1;
    mkdir_p(path);
    return 0;
}

void InkViewMain(iv_handler handler)
{
    if (const char *ew = getenv("WIKI_SIM_W")) { int v = atoi(ew); if (v >= 480 && v <= 2400) g_base_w = v; }
    if (const char *eh = getenv("WIKI_SIM_H")) { int v = atoi(eh); if (v >= 480 && v <= 2400) g_base_h = v; }
    if (const char *ed = getenv("WIKI_SIM_DPI")) { int v = atoi(ed); if (v >= 100 && v <= 600) g_screen_dpi = v; }
    g_screen_w = g_base_w;
    g_screen_h = g_base_h;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
    {
        fprintf(stderr, "[sim] SDL_Init failed: %s\n", SDL_GetError());
        return;
    }
    if (TTF_Init() != 0)
    {
        fprintf(stderr, "[sim] TTF_Init failed: %s\n", TTF_GetError());
        SDL_Quit();
        return;
    }

    int win_h = 810;
    int win_w = (int)std::lround((double)win_h * (double)g_screen_w / (double)g_screen_h);
    g_window = SDL_CreateWindow("WikiReader - PocketBook Simulator (Arrows/PgUp/PgDn: pages, Backspace: back, R: rotate)",
                                SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                win_w, win_h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_window)
    {
        fprintf(stderr, "[sim] SDL_CreateWindow failed: %s\n", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return;
    }

    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer)
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);

    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, g_screen_w, g_screen_h);

    g_fb.assign((size_t)g_screen_w * (size_t)g_screen_h * 3, 255);
    g_present = g_fb;

    g_screen_canvas.width = g_screen_w;
    g_screen_canvas.height = g_screen_h;
    g_screen_canvas.scanline = g_screen_w * 3;
    g_screen_canvas.depth = 24;
    g_screen_canvas.clipx1 = 0;
    g_screen_canvas.clipy1 = 0;
    g_screen_canvas.clipx2 = g_screen_w - 1;
    g_screen_canvas.clipy2 = g_screen_h - 1;
    g_screen_canvas.addr = g_fb.data();
    g_active_canvas = &g_screen_canvas;

    g_ui_font_bold  = OpenFont("LiberationSans-Bold", 24, 1);
    g_ui_font_reg   = OpenFont("LiberationSans", 22, 1);
    g_ui_font_small = OpenFont("LiberationSans", 18, 1);

    handler(EVT_INIT, 0, 0);

    bool mouse_down = false;
    bool long_press_fired = false;
    Uint64 down_time = 0;
    int down_x = 0, down_y = 0;

    SDL_Event ev;
    while (g_running)
    {
        while (SDL_PollEvent(&ev))
        {
            if (ev.type == SDL_QUIT)
            {
                g_running = false;
                break;
            }
            else if (ev.type == SDL_WINDOWEVENT)
            {
                g_needs_present = true;
            }
            else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT)
            {
                int sx = 0, sy = 0;
                if (map_window_to_screen(ev.button.x, ev.button.y, sx, sy))
                {
                    mouse_down = true;
                    long_press_fired = false;
                    down_time = SDL_GetTicks64();
                    down_x = sx;
                    down_y = sy;
                    handler(EVT_POINTERDOWN, sx, sy);
                }
            }
            else if (ev.type == SDL_MOUSEMOTION && mouse_down)
            {
                int sx = 0, sy = 0;
                if (map_window_to_screen(ev.motion.x, ev.motion.y, sx, sy))
                {
                    if (abs(sx - down_x) > 20 || abs(sy - down_y) > 20)
                        long_press_fired = true; // cancel long press if dragged
                    handler(EVT_POINTERMOVE, sx, sy);
                }
            }
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT)
            {
                if (mouse_down)
                {
                    mouse_down = false;
                    int sx = 0, sy = 0;
                    if (map_window_to_screen(ev.button.x, ev.button.y, sx, sy))
                        handler(EVT_POINTERUP, sx, sy);
                }
            }
            else if (ev.type == SDL_KEYDOWN)
            {
                SDL_Keycode k = ev.key.keysym.sym;
                if (k == SDLK_LEFT || k == SDLK_PAGEUP)
                    handler(EVT_KEYPRESS, IV_KEY_PREV, 0);
                else if (k == SDLK_RIGHT || k == SDLK_PAGEDOWN)
                    handler(EVT_KEYPRESS, IV_KEY_NEXT, 0);
                else if (k == SDLK_BACKSPACE || k == SDLK_ESCAPE)
                    handler(EVT_KEYPRESS, HWKEY_PREV, 0);
                else if (k == SDLK_r)
                {
                    int next_orient = (g_orientation == ROTATE0 || g_orientation == ROTATE180)
                                          ? ROTATE90 : ROTATE0;
                    handler(EVT_ORIENTATION, next_orient, 0);
                }
                else if (k == SDLK_q && (ev.key.keysym.mod & KMOD_CTRL))
                    g_running = false;
            }
        }

        Uint64 now = SDL_GetTicks64();
        if (mouse_down && !long_press_fired && now - down_time >= 550)
        {
            long_press_fired = true;
            handler(EVT_POINTERLONG, down_x, down_y);
        }

        if (g_toast.active && now >= g_toast.expire_ms)
        {
            g_toast.active = false;
            g_needs_present = true;
        }

        // Fire due weak timers
        std::vector<iv_timerproc> due;
        for (std::map<std::string, TimerEntry>::iterator it = g_timers.begin(); it != g_timers.end(); )
        {
            if (now >= it->second.due_ms)
            {
                due.push_back(it->second.proc);
                it = g_timers.erase(it);
            }
            else
            {
                ++it;
            }
        }
        for (size_t i = 0; i < due.size(); i++)
            due[i]();

        if (g_needs_present)
            present_frame();

        SDL_Delay(16);
    }

    handler(EVT_EXIT, 0, 0);

    if (g_ui_font_bold) CloseFont(g_ui_font_bold);
    if (g_ui_font_reg) CloseFont(g_ui_font_reg);
    if (g_ui_font_small) CloseFont(g_ui_font_small);

    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    TTF_Quit();
    SDL_Quit();
}

} // extern "C"

namespace
{
struct SimDictEntry
{
    const char *word;
    const char *def;
};

static const SimDictEntry SIM_EN_ENTRIES[] = {
    {"algorithm", "<b>algorithm</b> <i>(n.)</i><br>A finite sequence of rigorous instructions, typically used to solve a class of specific problems or to perform a computation."},
    {"matrix", "<b>matrix</b> <i>(n.)</i><br>1. A rectangular array of numbers, symbols, or expressions arranged in rows and columns.<br>2. An environment or material in which something develops."},
    {"quantum", "<b>quantum</b> <i>(n.)</i><br>The minimum amount of any physical entity involved in an interaction."},
    {"wikipedia", "<b>Wikipedia</b> <i>(n.)</i><br>A free online encyclopedia written and maintained by a community of volunteers."}
};
static const int SIM_EN_COUNT = (int)(sizeof(SIM_EN_ENTRIES) / sizeof(SIM_EN_ENTRIES[0]));

static const SimDictEntry SIM_CS_ENTRIES[] = {
    {"algebra", "<b>algebra</b> <i>(ž.)</i><br>Obor matematiky zabývající se algebraickými strukturami, operacemi a rovnicemi."},
    {"matice", "<b>matice</b> <i>(ž.)</i><br>Obdélníkové schéma čísel nebo jiných prvků uspořádaných do řádků a sloupců."},
    {"násobení", "<b>násobení</b> <i>(s.)</i><br>Základní aritmetická nebo algebraická operace přiřazující dvěma činitelům jejich součin."}
};
static const int SIM_CS_COUNT = (int)(sizeof(SIM_CS_ENTRIES) / sizeof(SIM_CS_ENTRIES[0]));

static char g_sim_dict_name_en[] = "English (Sim)";
static char g_sim_dict_name_cs[] = "Czech (Sim)";
static char *g_sim_dict_list[] = {g_sim_dict_name_en, g_sim_dict_name_cs, NULL};
static int g_sim_dict_active = -1;
static int g_sim_dict_cursor = 0;

std::string sim_lower_ascii(const char *s)
{
    std::string r;
    if (!s) return r;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p)
        r.push_back((*p >= 'A' && *p <= 'Z') ? (char)(*p + 32) : (char)*p);
    return r;
}
} // namespace

extern "C" {

char **EnumDictionaries(void)
{
    return g_sim_dict_list;
}

bool OpenDictionary(const char *name)
{
    if (!name) return false;
    if (strcmp(name, g_sim_dict_name_en) == 0) { g_sim_dict_active = 0; g_sim_dict_cursor = 0; return true; }
    if (strcmp(name, g_sim_dict_name_cs) == 0) { g_sim_dict_active = 1; g_sim_dict_cursor = 0; return true; }
    return false;
}

void CloseDictionary(void)
{
    g_sim_dict_active = -1;
}

const char *DictionaryOpened(void)
{
    if (g_sim_dict_active == 0) return g_sim_dict_name_en;
    if (g_sim_dict_active == 1) return g_sim_dict_name_cs;
    return NULL;
}

int LookupWord(const char *what, char **word, char **trans)
{
    if (word) *word = NULL;
    if (trans) *trans = NULL;
    if (g_sim_dict_active < 0 || !what || !what[0]) return LOOKUP_WORD_NOT_FOUND;

    const SimDictEntry *arr = (g_sim_dict_active == 1) ? SIM_CS_ENTRIES : SIM_EN_ENTRIES;
    int cnt = (g_sim_dict_active == 1) ? SIM_CS_COUNT : SIM_EN_COUNT;
    std::string q = sim_lower_ascii(what);

    for (int i = 0; i < cnt; i++)
    {
        if (sim_lower_ascii(arr[i].word) == q)
        {
            g_sim_dict_cursor = i;
            if (word) *word = (char *)arr[i].word;
            if (trans) *trans = (char *)arr[i].def;
            return LOOKUP_WORD_FOUND_EXACT;
        }
    }
    for (int i = 0; i < cnt; i++)
    {
        std::string w = sim_lower_ascii(arr[i].word);
        if (w.find(q) == 0 || q.find(w) == 0)
        {
            g_sim_dict_cursor = i;
            if (word) *word = (char *)arr[i].word;
            if (trans) *trans = (char *)arr[i].def;
            return LOOKUP_WORD_FOUND_SIMILAR;
        }
    }
    return LOOKUP_WORD_NOT_FOUND;
}

int LookupPrevious(char **word, char **trans)
{
    if (g_sim_dict_active < 0) return LOOKUP_WORD_NOT_FOUND;
    const SimDictEntry *arr = (g_sim_dict_active == 1) ? SIM_CS_ENTRIES : SIM_EN_ENTRIES;
    int cnt = (g_sim_dict_active == 1) ? SIM_CS_COUNT : SIM_EN_COUNT;
    g_sim_dict_cursor = (g_sim_dict_cursor - 1 + cnt) % cnt;
    if (word) *word = (char *)arr[g_sim_dict_cursor].word;
    if (trans) *trans = (char *)arr[g_sim_dict_cursor].def;
    return LOOKUP_WORD_FOUND_EXACT;
}

int LookupNext(char **word, char **trans)
{
    if (g_sim_dict_active < 0) return LOOKUP_WORD_NOT_FOUND;
    const SimDictEntry *arr = (g_sim_dict_active == 1) ? SIM_CS_ENTRIES : SIM_EN_ENTRIES;
    int cnt = (g_sim_dict_active == 1) ? SIM_CS_COUNT : SIM_EN_COUNT;
    g_sim_dict_cursor = (g_sim_dict_cursor + 1) % cnt;
    if (word) *word = (char *)arr[g_sim_dict_cursor].word;
    if (trans) *trans = (char *)arr[g_sim_dict_cursor].def;
    return LOOKUP_WORD_FOUND_EXACT;
}

} // extern "C"
