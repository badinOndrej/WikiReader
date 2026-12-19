#include "image_loader.h"
#include "storage.h"
#include "wiki_api.h"

#include <jpeglib.h>
#include <png.h>

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace
{
struct JpegErrMgr
{
    struct jpeg_error_mgr pub;
    jmp_buf setjmp_buffer;
};

void jpeg_error_exit_cb(j_common_ptr cinfo)
{
    JpegErrMgr *myerr = (JpegErrMgr *)cinfo->err;
    longjmp(myerr->setjmp_buffer, 1);
}

bool decode_jpeg_rgb(const std::vector<uint8_t> &bytes, std::vector<uint8_t> &out_rgb, int &out_w, int &out_h)
{
    if (bytes.size() < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8)
        return false;

    struct jpeg_decompress_struct cinfo;
    JpegErrMgr jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_error_exit_cb;

    if (setjmp(jerr.setjmp_buffer))
    {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, bytes.data(), (unsigned long)bytes.size());
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK)
    {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    int w = (int)cinfo.output_width;
    int h = (int)cinfo.output_height;
    if (w <= 0 || h <= 0 || w > 6000 || h > 6000 || cinfo.output_components != 3)
    {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    out_w = w;
    out_h = h;
    out_rgb.assign((size_t)w * (size_t)h * 3, 255);

    while ((int)cinfo.output_scanline < h)
    {
        unsigned char *row = &out_rgb[(size_t)cinfo.output_scanline * (size_t)w * 3];
        jpeg_read_scanlines(&cinfo, &row, 1);
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    return true;
}

struct PngMemReader
{
    const uint8_t *data;
    size_t size;
    size_t offset;
};

void png_read_mem_cb(png_structp png_ptr, png_bytep out_bytes, png_size_t count)
{
    PngMemReader *r = (PngMemReader *)png_get_io_ptr(png_ptr);
    if (!r || r->offset + count > r->size)
    {
        png_error(png_ptr, "PNG read past EOF");
        return;
    }
    memcpy(out_bytes, r->data + r->offset, count);
    r->offset += count;
}

bool decode_png_rgb(const std::vector<uint8_t> &bytes, std::vector<uint8_t> &out_rgb, int &out_w, int &out_h)
{
    if (bytes.size() < 8 || png_sig_cmp(bytes.data(), 0, 8) != 0)
        return false;

    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png_ptr) return false;
    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr)
    {
        png_destroy_read_struct(&png_ptr, NULL, NULL);
        return false;
    }

    if (setjmp(png_jmpbuf(png_ptr)))
    {
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }

    PngMemReader reader = {bytes.data(), bytes.size(), 0};
    png_set_read_fn(png_ptr, &reader, png_read_mem_cb);

    png_read_info(png_ptr, info_ptr);
    png_uint_32 w = png_get_image_width(png_ptr, info_ptr);
    png_uint_32 h = png_get_image_height(png_ptr, info_ptr);
    int color_type = png_get_color_type(png_ptr, info_ptr);
    int bit_depth = png_get_bit_depth(png_ptr, info_ptr);

    if (w == 0 || h == 0 || w > 6000 || h > 6000)
    {
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }

    if (bit_depth == 16) png_set_strip_16(png_ptr);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png_ptr);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png_ptr);
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png_ptr);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png_ptr);

    // Composite alpha onto white paper background (critical for transparent Wikipedia diagrams/PNGs!)
    png_color_16 white_bg;
    memset(&white_bg, 0, sizeof(white_bg));
    white_bg.red = 255;
    white_bg.green = 255;
    white_bg.blue = 255;
    white_bg.gray = 255;
    png_set_background(png_ptr, &white_bg, PNG_BACKGROUND_GAMMA_SCREEN, 0, 1.0);
    png_set_strip_alpha(png_ptr);
    png_read_update_info(png_ptr, info_ptr);

    png_size_t rowbytes = png_get_rowbytes(png_ptr, info_ptr);
    if (rowbytes < (png_size_t)w * 3)
    {
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }

    std::vector<uint8_t> raw((size_t)h * rowbytes);
    std::vector<png_bytep> row_ptrs((size_t)h);
    for (png_uint_32 y = 0; y < h; y++)
        row_ptrs[y] = &raw[(size_t)y * rowbytes];

    png_read_image(png_ptr, row_ptrs.data());
    png_read_end(png_ptr, NULL);
    png_destroy_read_struct(&png_ptr, &info_ptr, NULL);

    out_w = (int)w;
    out_h = (int)h;
    out_rgb.resize((size_t)w * (size_t)h * 3);
    for (int y = 0; y < out_h; y++)
    {
        memcpy(&out_rgb[(size_t)y * (size_t)out_w * 3],
               &raw[(size_t)y * rowbytes],
               (size_t)out_w * 3);
    }
    return true;
}

std::map<std::string, ibitmap *> g_memcache;
std::set<std::string> g_failed_urls;
} // namespace

ibitmap *decode_and_scale_image(const std::vector<uint8_t> &bytes, int max_w, int max_h,
                                bool color_mode, double max_upscale,
                                int *out_src_w, int *out_src_h)
{
    if (bytes.empty() || max_w < 8 || max_h < 8)
        return NULL;

    std::vector<uint8_t> rgb;
    int sw = 0, sh = 0;
    bool ok = decode_jpeg_rgb(bytes, rgb, sw, sh);
    if (!ok)
        ok = decode_png_rgb(bytes, rgb, sw, sh);
    if (!ok || sw <= 0 || sh <= 0)
        return NULL;

    if (out_src_w) *out_src_w = sw;
    if (out_src_h) *out_src_h = sh;

    if (max_upscale < 1.0) max_upscale = 1.0;
    double fit_scale = std::min((double)max_w / (double)sw, (double)max_h / (double)sh);
    double scale = std::min(fit_scale, max_upscale);
    if (scale <= 0.0) scale = 1.0;

    int dw = std::max(1, (int)std::lround(sw * scale));
    int dh = std::max(1, (int)std::lround(sh * scale));

    // Safety memory cap on e-readers (max ~3200px per dimension)
    if (dw > 3200 || dh > 3200)
    {
        double clamp = std::min(3200.0 / (double)dw, 3200.0 / (double)dh);
        dw = std::max(1, (int)std::lround(dw * clamp));
        dh = std::max(1, (int)std::lround(dh * clamp));
        scale *= clamp;
    }

    ibitmap *bmp = NewBitmap24(dw, dh);
    if (!bmp) return NULL;

    if (scale > 1.001)
    {
        // Smooth bilinear upsampling
        double x_ratio = (dw > 1) ? ((double)(sw - 1) / (double)(dw - 1)) : 0.0;
        double y_ratio = (dh > 1) ? ((double)(sh - 1) / (double)(dh - 1)) : 0.0;

        for (int dy = 0; dy < dh; dy++)
        {
            double gy = dy * y_ratio;
            int y0 = (int)gy;
            int y1 = std::min(sh - 1, y0 + 1);
            double fy = gy - y0;

            const uint8_t *row0 = &rgb[(size_t)y0 * (size_t)sw * 3];
            const uint8_t *row1 = &rgb[(size_t)y1 * (size_t)sw * 3];
            unsigned char *dst = bmp->data + (size_t)dy * (size_t)bmp->scanline;

            for (int dx = 0; dx < dw; dx++)
            {
                double gx = dx * x_ratio;
                int x0 = (int)gx;
                int x1 = std::min(sw - 1, x0 + 1);
                double fx = gx - x0;

                double w00 = (1.0 - fx) * (1.0 - fy);
                double w10 = fx * (1.0 - fy);
                double w01 = (1.0 - fx) * fy;
                double w11 = fx * fy;

                unsigned char r = (unsigned char)(row0[x0 * 3 + 0] * w00 + row0[x1 * 3 + 0] * w10 +
                                                  row1[x0 * 3 + 0] * w01 + row1[x1 * 3 + 0] * w11 + 0.5);
                unsigned char g = (unsigned char)(row0[x0 * 3 + 1] * w00 + row0[x1 * 3 + 1] * w10 +
                                                  row1[x0 * 3 + 1] * w01 + row1[x1 * 3 + 1] * w11 + 0.5);
                unsigned char b = (unsigned char)(row0[x0 * 3 + 2] * w00 + row0[x1 * 3 + 2] * w10 +
                                                  row1[x0 * 3 + 2] * w01 + row1[x1 * 3 + 2] * w11 + 0.5);

                if (color_mode)
                {
                    dst[dx * 3 + 0] = r;
                    dst[dx * 3 + 1] = g;
                    dst[dx * 3 + 2] = b;
                }
                else
                {
                    unsigned char gray = (unsigned char)((77u * r + 151u * g + 28u * b) >> 8);
                    dst[dx * 3 + 0] = gray;
                    dst[dx * 3 + 1] = gray;
                    dst[dx * 3 + 2] = gray;
                }
            }
        }
        return bmp;
    }

    double x_ratio = (double)sw / (double)dw;
    double y_ratio = (double)sh / (double)dh;

    for (int dy = 0; dy < dh; dy++)
    {
        int sy0 = (int)(dy * y_ratio);
        int sy1 = (int)std::ceil((dy + 1) * y_ratio);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > sh) sy1 = sh;

        unsigned char *dst = bmp->data + (size_t)dy * (size_t)bmp->scanline;
        for (int dx = 0; dx < dw; dx++)
        {
            int sx0 = (int)(dx * x_ratio);
            int sx1 = (int)std::ceil((dx + 1) * x_ratio);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > sw) sx1 = sw;

            unsigned int sum_r = 0, sum_g = 0, sum_b = 0;
            unsigned int cnt = 0;
            for (int sy = sy0; sy < sy1; sy++)
            {
                const uint8_t *row = &rgb[(size_t)sy * (size_t)sw * 3];
                for (int sx = sx0; sx < sx1; sx++)
                {
                    sum_r += row[sx * 3 + 0];
                    sum_g += row[sx * 3 + 1];
                    sum_b += row[sx * 3 + 2];
                    cnt++;
                }
            }
            unsigned char r = (unsigned char)(cnt > 0 ? (sum_r / cnt) : 255);
            unsigned char g = (unsigned char)(cnt > 0 ? (sum_g / cnt) : 255);
            unsigned char b = (unsigned char)(cnt > 0 ? (sum_b / cnt) : 255);
            if (color_mode)
            {
                dst[dx * 3 + 0] = r;
                dst[dx * 3 + 1] = g;
                dst[dx * 3 + 2] = b;
            }
            else
            {
                unsigned char gray = (unsigned char)((77u * r + 151u * g + 28u * b) >> 8);
                dst[dx * 3 + 0] = gray;
                dst[dx * 3 + 1] = gray;
                dst[dx * 3 + 2] = gray;
            }
        }
    }

    return bmp;
}

void image_memcache_clear()
{
    for (std::map<std::string, ibitmap *>::iterator it = g_memcache.begin();
         it != g_memcache.end(); ++it)
    {
        if (it->second)
            free(it->second);
    }
    g_memcache.clear();
    g_failed_urls.clear();
}

ibitmap *image_memcache_get_or_load(const std::string &url, int max_w, int max_h,
                                    bool allow_network, bool color_mode)
{
    if (url.empty()) return NULL;

    std::map<std::string, ibitmap *>::iterator it = g_memcache.find(url);
    if (it != g_memcache.end())
        return it->second;

    if (g_failed_urls.count(url))
        return NULL;

    std::vector<uint8_t> bytes;
    bool have_bytes = storage_get_cached_image(url, bytes);
    if (!have_bytes && allow_network)
    {
        std::string err;
        if (wiki_fetch_binary(url, bytes, &err) && !bytes.empty())
        {
            storage_put_cached_image(url, bytes);
            have_bytes = true;
        }
    }

    if (!have_bytes)
    {
        if (allow_network)
            g_failed_urls.insert(url);
        return NULL;
    }

    ibitmap *bmp = decode_and_scale_image(bytes, max_w, max_h, color_mode);
    if (!bmp)
    {
        g_failed_urls.insert(url);
        return NULL;
    }

    g_memcache[url] = bmp;
    return bmp;
}
