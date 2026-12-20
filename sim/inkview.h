#ifndef SIM_INKVIEW_H
#define SIM_INKVIEW_H

#include <stddef.h>

#define FLASHDIR "./sim_data"

#define BLACK 0x000000
#define DGRAY 0x555555
#define LGRAY 0xAAAAAA
#define WHITE 0xFFFFFF

#define ALIGN_LEFT    1
#define ALIGN_CENTER  2
#define ALIGN_RIGHT   4
#define ALIGN_FIT     8
#define VALIGN_TOP    16
#define VALIGN_MIDDLE 32
#define VALIGN_BOTTOM 64
#define DOTS          512

#define PANEL_DISABLED     0
#define PANEL_ENABLED      (1 << 1)
#define PANEL_NO_FB_OFFSET (1 << 3)

#define ICON_INFORMATION 1
#define ICON_QUESTION    2
#define ICON_WARNING     3
#define ICON_ERROR       4

#define KBD_NORMAL     0
#define KBD_FIRSTUPPER 1
#define KBD_NUMERIC    4

#define EVT_INIT        1
#define EVT_EXIT        2
#define EVT_KEYPRESS    3
#define EVT_POINTERDOWN 4
#define EVT_POINTERMOVE 5
#define EVT_POINTERUP   6
#define EVT_POINTERLONG 7
#define EVT_ORIENTATION 32

#define ROTATE0   0
#define ROTATE90  1
#define ROTATE270 2
#define ROTATE180 3

#define IV_KEY_PREV  10
#define IV_KEY_PREV2 11
#define IV_KEY_NEXT  12
#define IV_KEY_NEXT2 13
#define HWKEY_PREV   14

#define NET_OK 0

typedef struct ifont_s ifont;

typedef struct ibitmap_s {
    int width;
    int height;
    int depth;
    int scanline;
    unsigned char data[1];
} ibitmap;

typedef struct icanvas_s {
    int width;
    int height;
    int scanline;
    int depth;
    int clipx1, clipy1, clipx2, clipy2;
    unsigned char *addr;
} icanvas;

typedef struct iv_netinfo_s {
    int connected;
    char name[64];
} iv_netinfo;

typedef struct control_panel_s control_panel;

typedef int (*iv_handler)(int type, int par1, int par2);
typedef void (*iv_keyboardhandler)(char *text);
typedef void (*iv_timerproc)(void);

#ifdef __cplusplus
extern "C" {
#endif

void InkViewMain(iv_handler h);
int ScreenWidth(void);
int ScreenHeight(void);
int get_screen_dpi(void);
void SetOrientation(int n);
int GetOrientation(void);
typedef enum
{
    APPLICATION_READER        = 0,
    APPLICATION_ATTRIBUTE_MAX = 31
} APPLICATION_ATTRIBUTE;

void SetCurrentApplicationAttribute(APPLICATION_ATTRIBUTE attribute, int on);
void SetPanelType(int type);
int PanelHeight(void);
int PanelHeightFBOffset(void);
int DrawPanel(const ibitmap *icon, const char *text, const char *title, int percent);
void ClearScreen(void);
void FullUpdate(void);
void SoftUpdate(void);
void PartialUpdate(int x, int y, int w, int h);
void DynamicUpdate(int x, int y, int w, int h);
void DynamicUpdateA2(int x, int y, int w, int h);
void ExitUpdateA2(void);
int IsInA2Update(void);
void CloseApp(void);

ifont *OpenFont(const char *name, int size, int aa);
void CloseFont(ifont *f);
void SetFont(ifont *f, int color);

void FillArea(int x, int y, int w, int h, int color);
void DrawRect(int x, int y, int w, int h, int color);
void DrawLine(int x1, int y1, int x2, int y2, int color);
void DrawString(int x, int y, const char *s);
int StringWidth(const char *s);
char *DrawTextRect(int x, int y, int w, int h, const char *s, int flags);

ibitmap *NewBitmap24(int w, int h);
void adjustBitmapDefault(ibitmap *bmp);
void DrawBitmap(int x, int y, const ibitmap *b);
void DrawBitmapArea(int x, int y, const ibitmap *b, int bx, int by, int bw, int bh);
icanvas *GetCanvas(void);

void Message(int icon, const char *title, const char *text, int timeout);
int DialogSynchro(int icon, const char *title, const char *text, const char *b1, const char *b2, const char *b3);
void OpenKeyboard(const char *title, char *buffer, int maxlen, int flags, iv_keyboardhandler cb);

iv_netinfo *NetInfo(void);
int NetConnect2(const char *name, bool showHourglass);
const char *NetError(int e);
void OpenNetworkInfo(void);
void OpenControlPanel(control_panel *ctx);

int GetBatteryPower(void);
int IsCharging(void);

void SetWeakTimer(const char *name, iv_timerproc proc, int ms);
void ClearTimer(iv_timerproc proc);

int iv_mkdir(const char *path, int mode);

#define LOOKUP_WORD_FOUND_EXACT   2
#define LOOKUP_WORD_FOUND_SIMILAR 1
#define LOOKUP_WORD_NOT_FOUND     0

char **EnumDictionaries(void);
bool OpenDictionary(const char *name);
void CloseDictionary(void);
const char *DictionaryOpened(void);
int LookupWord(const char *what, char **word, char **trans);
int LookupPrevious(char **word, char **trans);
int LookupNext(char **word, char **trans);

#ifdef __cplusplus
}
#endif

#endif // SIM_INKVIEW_H
