#ifndef WIKI_READER_MATH_LAYOUT_H
#define WIKI_READER_MATH_LAYOUT_H

#include "inkview.h"

#include <string>
#include <vector>

struct MathTextDraw
{
    int x;
    int y;
    int w;
    int h;
    ifont *font;
    int color;
    std::string text;
};

struct MathRectDraw
{
    int x;
    int y;
    int w;
    int h;
    int color;
};

struct MathLineDraw
{
    int x1;
    int y1;
    int x2;
    int y2;
    int thickness;
    int color;
};

struct MathRenderResult
{
    int width;
    int height;
    int axis_y; // vertical offset from top of box to the math axis / text center
    std::vector<MathTextDraw> texts;
    std::vector<MathRectDraw> rects;
    std::vector<MathLineDraw> lines;

    MathRenderResult() : width(0), height(0), axis_y(0) {}
};

struct MathFontSet
{
    // Index 0 = display/normal size, 1 = medium/script size (74%), 2 = small/scriptscript (58%)
    ifont *serif_reg[3];
    ifont *serif_ita[3];
    ifont *serif_bld[3];
    ifont *serif_bi[3];
    ifont *sym[3];
    ifont *big_sym; // 145% for ∑, ∏, ∫

    int font_h[3];
    int big_h;

    MathFontSet();
};

void open_math_fonts(MathFontSet &mf, int body_px);
void close_math_fonts(MathFontSet &mf);

// Normalize Plane-1 Unicode Math Alphanumeric Symbols (U+1D400..U+1D7FF) into BMP text,
// returning style hints (bold/italic) detected from the Plane-1 block.
std::string normalize_math_alphanum_styled(const std::string &s, bool *out_bold = NULL, bool *out_italic = NULL);

// Lay out a MathML <math>...</math> XML snippet into 2D positioned draw commands
// fitting within max_width (breaking at top-level '=' / '+' / ',' if wider than max_width).
bool layout_mathml_2d(const std::string &mathml_xml, const MathFontSet &mf,
                      int max_width, bool color_mode, float ui_scale,
                      MathRenderResult &out);

#endif // WIKI_READER_MATH_LAYOUT_H
