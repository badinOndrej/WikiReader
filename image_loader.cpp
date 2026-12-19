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

// ============================================================================
// Pure C++14 GIF87a / GIF89a Decoder (LZW, Interlacing, Transparency, Disposal)
// ============================================================================
bool is_gif_sig(const std::vector<uint8_t> &bytes)
{
    if (bytes.size() < 14) return false;
    return (memcmp(bytes.data(), "GIF87a", 6) == 0 ||
            memcmp(bytes.data(), "GIF89a", 6) == 0);
}

inline int read_u16le(const std::vector<uint8_t> &b, size_t pos)
{
    return (int)b[pos] | ((int)b[pos + 1] << 8);
}

bool gif_lzw_decode(const std::vector<uint8_t> &lzw_data, int min_code_size,
                    size_t expected_pixels, std::vector<uint8_t> &out_indices)
{
    if (min_code_size < 2 || min_code_size > 8) return false;
    out_indices.clear();
    out_indices.reserve(expected_pixels);

    const int clear_code = 1 << min_code_size;
    const int eoi_code = clear_code + 1;
    int code_size = min_code_size + 1;
    int code_mask = (1 << code_size) - 1;
    int next_code = eoi_code + 1;

    int prefix[4096];
    uint8_t suffix[4096];
    uint8_t first_ch[4096];
    uint8_t stack[4096];

    for (int i = 0; i < clear_code; i++)
    {
        prefix[i] = -1;
        suffix[i] = (uint8_t)i;
        first_ch[i] = (uint8_t)i;
    }

    int prev_code = -1;
    uint32_t bit_buf = 0;
    int bit_cnt = 0;
    size_t byte_pos = 0;

    while (out_indices.size() < expected_pixels)
    {
        while (bit_cnt < code_size && byte_pos < lzw_data.size())
        {
            bit_buf |= ((uint32_t)lzw_data[byte_pos++]) << bit_cnt;
            bit_cnt += 8;
        }
        if (bit_cnt < code_size)
            break;

        int code = (int)(bit_buf & (uint32_t)code_mask);
        bit_buf >>= code_size;
        bit_cnt -= code_size;

        if (code == clear_code)
        {
            code_size = min_code_size + 1;
            code_mask = (1 << code_size) - 1;
            next_code = eoi_code + 1;
            prev_code = -1;
            continue;
        }
        if (code == eoi_code)
            break;

        if (prev_code < 0)
        {
            if (code >= clear_code)
                break;
            out_indices.push_back((uint8_t)code);
            prev_code = code;
            continue;
        }

        int sp = 0;
        int cur = code;
        if (cur == next_code)
        {
            if (sp < 4096) stack[sp++] = first_ch[prev_code];
            cur = prev_code;
        }
        else if (cur > next_code)
        {
            break; // malformed code
        }

        while (cur >= clear_code && sp < 4096)
        {
            stack[sp++] = suffix[cur];
            cur = prefix[cur];
            if (cur < 0) break;
        }
        if (cur < 0 || cur >= clear_code)
            break;

        uint8_t first = (uint8_t)cur;
        if (sp < 4096) stack[sp++] = first;

        while (sp > 0 && out_indices.size() < expected_pixels)
            out_indices.push_back(stack[--sp]);

        if (next_code < 4096)
        {
            prefix[next_code] = prev_code;
            suffix[next_code] = first;
            first_ch[next_code] = first_ch[prev_code];
            next_code++;
            if (next_code == (1 << code_size) && code_size < 12)
            {
                code_size++;
                code_mask = (1 << code_size) - 1;
            }
        }
        prev_code = code;
    }

    return !out_indices.empty();
}

ibitmap *scale_rgb_to_bitmap(const std::vector<uint8_t> &rgb, int sw, int sh,
                             int max_w, int max_h, bool color_mode, double max_upscale,
                             bool fast_scale = false)
{
    if (sw <= 0 || sh <= 0 || max_w < 8 || max_h < 8 ||
        rgb.size() < (size_t)sw * (size_t)sh * 3)
        return NULL;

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

    // Fast integer nearest-neighbor path for smooth animated GIF playback on ARM e-readers
    if (fast_scale)
    {
        std::vector<int> sx_lut((size_t)dw);
        for (int dx = 0; dx < dw; dx++)
            sx_lut[(size_t)dx] = std::min(sw - 1, (int)(((long long)dx * sw) / dw));

        // When upscaling a color GIF during playback, run PocketBook's Kaleido color
        // calibration at native source resolution first (much fewer pixels -> keeps A2 fast).
        ibitmap *adj_src = NULL;
        if (color_mode && (long long)sw * sh < (long long)dw * dh)
        {
            adj_src = NewBitmap24(sw, sh);
            if (adj_src)
            {
                for (int sy = 0; sy < sh; sy++)
                {
                    memcpy(adj_src->data + (size_t)sy * (size_t)adj_src->scanline,
                           &rgb[(size_t)sy * (size_t)sw * 3],
                           (size_t)sw * 3);
                }
                adjustBitmapDefault(adj_src);
            }
        }

        for (int dy = 0; dy < dh; dy++)
        {
            int sy = std::min(sh - 1, (int)(((long long)dy * sh) / dh));
            const uint8_t *src_row = adj_src
                                         ? (const uint8_t *)(adj_src->data + (size_t)sy * (size_t)adj_src->scanline)
                                         : &rgb[(size_t)sy * (size_t)sw * 3];
            unsigned char *dst = bmp->data + (size_t)dy * (size_t)bmp->scanline;
            if (color_mode)
            {
                for (int dx = 0; dx < dw; dx++)
                {
                    const uint8_t *sp = src_row + sx_lut[(size_t)dx] * 3;
                    dst[dx * 3 + 0] = sp[0];
                    dst[dx * 3 + 1] = sp[1];
                    dst[dx * 3 + 2] = sp[2];
                }
            }
            else
            {
                for (int dx = 0; dx < dw; dx++)
                {
                    const uint8_t *sp = src_row + sx_lut[(size_t)dx] * 3;
                    unsigned char gray = (unsigned char)((77u * sp[0] + 151u * sp[1] + 28u * sp[2]) >> 8);
                    dst[dx * 3 + 0] = gray;
                    dst[dx * 3 + 1] = gray;
                    dst[dx * 3 + 2] = gray;
                }
            }
        }
        if (adj_src)
            free(adj_src);
        else if (color_mode)
            adjustBitmapDefault(bmp);
        return bmp;
    }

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
        if (color_mode)
            adjustBitmapDefault(bmp);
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

    if (color_mode)
        adjustBitmapDefault(bmp);
    return bmp;
}

std::map<std::string, ibitmap *> g_memcache;
std::set<std::string> g_failed_urls;
} // namespace

GifPlayer::GifPlayer()
    : data_(NULL), canvas_w_(0), canvas_h_(0), cur_idx_(-1),
      pending_disposal_(0), pending_left_(0), pending_top_(0),
      pending_fw_(0), pending_fh_(0)
{
}

GifPlayer::~GifPlayer()
{
    close();
}

void GifPlayer::close()
{
    data_ = NULL;
    canvas_w_ = 0;
    canvas_h_ = 0;
    gct_.clear();
    frames_.clear();
    cur_idx_ = -1;
    canvas_.clear();
    prev_canvas_.clear();
    pending_disposal_ = 0;
    pending_left_ = pending_top_ = pending_fw_ = pending_fh_ = 0;
}

bool GifPlayer::open(const std::vector<uint8_t> &bytes)
{
    close();
    if (!is_gif_sig(bytes)) return false;

    int cw = read_u16le(bytes, 6);
    int ch = read_u16le(bytes, 8);
    if (cw <= 0 || ch <= 0 || cw > 4096 || ch > 4096)
        return false;

    uint8_t lsd_packed = bytes[10];
    size_t pos = 13;
    if (lsd_packed & 0x80)
    {
        size_t gct_bytes = (size_t)3 * ((size_t)1 << ((lsd_packed & 0x07) + 1));
        if (pos + gct_bytes > bytes.size()) return false;
        gct_.assign(bytes.begin() + pos, bytes.begin() + pos + gct_bytes);
        pos += gct_bytes;
    }

    int gce_disposal = 0;
    bool gce_has_trans = false;
    uint8_t gce_trans_idx = 0;
    int gce_delay_ms = 100;

    // Fast O(file size) header scan: indexes ALL frames without LZW decompression
    while (pos < bytes.size())
    {
        uint8_t intro = bytes[pos++];
        if (intro == 0x3B) break;

        if (intro == 0x21)
        {
            if (pos >= bytes.size()) break;
            uint8_t label = bytes[pos++];
            if (label == 0xF9 && pos < bytes.size())
            {
                uint8_t bsz = bytes[pos++];
                if (bsz >= 4 && pos + bsz <= bytes.size())
                {
                    uint8_t gpacked = bytes[pos];
                    gce_disposal = (gpacked >> 2) & 0x07;
                    gce_has_trans = (gpacked & 0x01) != 0;
                    int delay_cs = read_u16le(bytes, pos + 1);
                    gce_delay_ms = (delay_cs <= 2) ? 100 : (delay_cs * 10);
                    gce_trans_idx = bytes[pos + 3];
                }
                pos += bsz;
            }
            while (pos < bytes.size())
            {
                uint8_t sbsz = bytes[pos++];
                if (sbsz == 0) break;
                if (pos + sbsz > bytes.size()) { pos = bytes.size(); break; }
                pos += sbsz;
            }
            continue;
        }

        if (intro != 0x2C) break;

        FrameMeta fm;
        fm.img_offset = pos - 1;
        fm.disposal = gce_disposal;
        fm.has_trans = gce_has_trans;
        fm.trans_idx = gce_trans_idx;
        fm.delay_ms = gce_delay_ms;

        if (pos + 9 > bytes.size()) break;
        uint8_t ipacked = bytes[pos + 8];
        pos += 9;

        if (ipacked & 0x80)
        {
            size_t lct_bytes = (size_t)3 * ((size_t)1 << ((ipacked & 0x07) + 1));
            if (pos + lct_bytes > bytes.size()) break;
            pos += lct_bytes;
        }
        if (pos >= bytes.size()) break;
        pos++; // LZW min code size

        while (pos < bytes.size())
        {
            uint8_t sbsz = bytes[pos++];
            if (sbsz == 0) break;
            if (pos + sbsz > bytes.size()) { pos = bytes.size(); break; }
            pos += sbsz;
        }

        frames_.push_back(fm);

        gce_disposal = 0;
        gce_has_trans = false;
        gce_trans_idx = 0;
        gce_delay_ms = 100;
    }

    if (frames_.empty())
    {
        close();
        return false;
    }

    data_ = &bytes;
    canvas_w_ = cw;
    canvas_h_ = ch;
    canvas_.assign((size_t)cw * (size_t)ch * 3, 255);
    cur_idx_ = -1;
    pending_disposal_ = 0;

    if (!decode_frame_into_canvas(0))
    {
        close();
        return false;
    }
    cur_idx_ = 0;
    return true;
}

int GifPlayer::current_delay_ms() const
{
    if (cur_idx_ >= 0 && cur_idx_ < (int)frames_.size())
        return frames_[(size_t)cur_idx_].delay_ms;
    return 100;
}

void GifPlayer::apply_pending_disposal()
{
    if (pending_disposal_ == 2)
    {
        for (int py = 0; py < pending_fh_; py++)
        {
            int cy = pending_top_ + py;
            if (cy < 0 || cy >= canvas_h_) continue;
            uint8_t *dst_row = &canvas_[(size_t)cy * (size_t)canvas_w_ * 3];
            for (int px = 0; px < pending_fw_; px++)
            {
                int cx = pending_left_ + px;
                if (cx < 0 || cx >= canvas_w_) continue;
                dst_row[cx * 3 + 0] = 255;
                dst_row[cx * 3 + 1] = 255;
                dst_row[cx * 3 + 2] = 255;
            }
        }
    }
    else if (pending_disposal_ == 3 && prev_canvas_.size() == canvas_.size())
    {
        canvas_.swap(prev_canvas_);
    }
    pending_disposal_ = 0;
}

bool GifPlayer::decode_frame_into_canvas(int idx)
{
    if (!data_ || idx < 0 || idx >= (int)frames_.size()) return false;
    const std::vector<uint8_t> &bytes = *data_;
    const FrameMeta &fm = frames_[(size_t)idx];
    size_t pos = fm.img_offset;
    if (pos + 10 > bytes.size() || bytes[pos] != 0x2C) return false;
    pos++;

    int left = read_u16le(bytes, pos + 0);
    int top  = read_u16le(bytes, pos + 2);
    int fw   = read_u16le(bytes, pos + 4);
    int fh   = read_u16le(bytes, pos + 6);
    uint8_t ipacked = bytes[pos + 8];
    pos += 9;

    std::vector<uint8_t> lct;
    if (ipacked & 0x80)
    {
        size_t lct_bytes = (size_t)3 * ((size_t)1 << ((ipacked & 0x07) + 1));
        if (pos + lct_bytes > bytes.size()) return false;
        lct.assign(bytes.begin() + pos, bytes.begin() + pos + lct_bytes);
        pos += lct_bytes;
    }
    const std::vector<uint8_t> &pal = lct.empty() ? gct_ : lct;
    bool interlaced = (ipacked & 0x40) != 0;

    if (pos >= bytes.size()) return false;
    int lzw_min = bytes[pos++];

    std::vector<uint8_t> lzw_data;
    while (pos < bytes.size())
    {
        uint8_t sbsz = bytes[pos++];
        if (sbsz == 0) break;
        if (pos + sbsz > bytes.size())
        {
            lzw_data.insert(lzw_data.end(), bytes.begin() + pos, bytes.end());
            pos = bytes.size();
            break;
        }
        lzw_data.insert(lzw_data.end(), bytes.begin() + pos, bytes.begin() + pos + sbsz);
        pos += sbsz;
    }

    if (fm.disposal == 3)
        prev_canvas_ = canvas_;

    if (fw > 0 && fh > 0 && !pal.empty())
    {
        std::vector<uint8_t> indices;
        size_t expected_px = (size_t)fw * (size_t)fh;
        if (gif_lzw_decode(lzw_data, lzw_min, expected_px, indices))
        {
            size_t pal_entries = pal.size() / 3;
            static const int IL_START[4] = {0, 4, 2, 1};
            static const int IL_STEP[4]  = {8, 8, 4, 2};

            if (!interlaced)
            {
                for (int py = 0; py < fh; py++)
                {
                    int cy = top + py;
                    if (cy < 0 || cy >= canvas_h_) continue;
                    size_t src_row = (size_t)py * (size_t)fw;
                    uint8_t *dst_row = &canvas_[(size_t)cy * (size_t)canvas_w_ * 3];
                    for (int px = 0; px < fw; px++)
                    {
                        size_t si = src_row + (size_t)px;
                        if (si >= indices.size()) break;
                        uint8_t ci = indices[si];
                        if (fm.has_trans && ci == fm.trans_idx) continue;
                        int cx = left + px;
                        if (cx < 0 || cx >= canvas_w_ || (size_t)ci >= pal_entries) continue;
                        dst_row[cx * 3 + 0] = pal[(size_t)ci * 3 + 0];
                        dst_row[cx * 3 + 1] = pal[(size_t)ci * 3 + 1];
                        dst_row[cx * 3 + 2] = pal[(size_t)ci * 3 + 2];
                    }
                }
            }
            else
            {
                size_t si = 0;
                for (int pass = 0; pass < 4; pass++)
                {
                    for (int py = IL_START[pass]; py < fh; py += IL_STEP[pass])
                    {
                        int cy = top + py;
                        uint8_t *dst_row = (cy >= 0 && cy < canvas_h_)
                                               ? &canvas_[(size_t)cy * (size_t)canvas_w_ * 3]
                                               : NULL;
                        for (int px = 0; px < fw; px++)
                        {
                            if (si >= indices.size()) break;
                            uint8_t ci = indices[si++];
                            if (!dst_row || (fm.has_trans && ci == fm.trans_idx)) continue;
                            int cx = left + px;
                            if (cx < 0 || cx >= canvas_w_ || (size_t)ci >= pal_entries) continue;
                            dst_row[cx * 3 + 0] = pal[(size_t)ci * 3 + 0];
                            dst_row[cx * 3 + 1] = pal[(size_t)ci * 3 + 1];
                            dst_row[cx * 3 + 2] = pal[(size_t)ci * 3 + 2];
                        }
                    }
                }
            }
        }
    }

    pending_disposal_ = fm.disposal;
    pending_left_ = left;
    pending_top_ = top;
    pending_fw_ = fw;
    pending_fh_ = fh;
    return true;
}

bool GifPlayer::next_frame()
{
    if (!is_open()) return false;
    if (frames_.size() <= 1) return true;

    int nxt = cur_idx_ + 1;
    if (nxt >= (int)frames_.size())
    {
        // Loop cleanly back to frame 0
        std::fill(canvas_.begin(), canvas_.end(), (uint8_t)255);
        pending_disposal_ = 0;
        if (!decode_frame_into_canvas(0)) return false;
        cur_idx_ = 0;
        return true;
    }

    apply_pending_disposal();
    if (!decode_frame_into_canvas(nxt)) return false;
    cur_idx_ = nxt;
    return true;
}

bool GifPlayer::seek_frame(int target_idx)
{
    if (!is_open()) return false;
    int n = (int)frames_.size();
    target_idx = ((target_idx % n) + n) % n;
    if (target_idx == cur_idx_) return true;

    if (target_idx < cur_idx_)
    {
        std::fill(canvas_.begin(), canvas_.end(), (uint8_t)255);
        pending_disposal_ = 0;
        if (!decode_frame_into_canvas(0)) return false;
        cur_idx_ = 0;
    }
    while (cur_idx_ < target_idx)
    {
        apply_pending_disposal();
        if (!decode_frame_into_canvas(cur_idx_ + 1)) return false;
        cur_idx_++;
    }
    return true;
}

ibitmap *GifPlayer::render_current(int max_w, int max_h, bool color_mode, double max_upscale,
                                   bool fast_scale) const
{
    if (!is_open() || cur_idx_ < 0) return NULL;
    return scale_rgb_to_bitmap(canvas_, canvas_w_, canvas_h_, max_w, max_h, color_mode, max_upscale, fast_scale);
}

bool is_gif_image(const std::vector<uint8_t> &bytes)
{
    return is_gif_sig(bytes);
}

bool decode_gif_animation(const std::vector<uint8_t> &bytes, int max_w, int max_h,
                          bool color_mode, double max_upscale,
                          std::vector<DecodedGifFrame> &out_frames,
                          int *out_src_w, int *out_src_h, int max_frames)
{
    out_frames.clear();
    if (max_frames < 1) max_frames = 1;
    GifPlayer player;
    if (!player.open(bytes)) return false;
    if (out_src_w) *out_src_w = player.width();
    if (out_src_h) *out_src_h = player.height();

    int n = std::min(player.frame_count(), max_frames);
    for (int i = 0; i < n; i++)
    {
        if (i > 0 && !player.next_frame()) break;
        ibitmap *bmp = player.render_current(max_w, max_h, color_mode, max_upscale);
        if (bmp)
        {
            DecodedGifFrame df;
            df.bmp = bmp;
            df.delay_ms = player.current_delay_ms();
            out_frames.push_back(df);
        }
    }
    return !out_frames.empty();
}

ibitmap *decode_and_scale_image(const std::vector<uint8_t> &bytes, int max_w, int max_h,
                                bool color_mode, double max_upscale,
                                int *out_src_w, int *out_src_h)
{
    if (bytes.empty() || max_w < 8 || max_h < 8)
        return NULL;

    // Fast path for GIF (decodes first frame cleanly for inline reader previews & probes)
    if (is_gif_sig(bytes))
    {
        GifPlayer player;
        if (!player.open(bytes)) return NULL;
        if (out_src_w) *out_src_w = player.width();
        if (out_src_h) *out_src_h = player.height();
        return player.render_current(max_w, max_h, color_mode, max_upscale);
    }

    std::vector<uint8_t> rgb;
    int sw = 0, sh = 0;
    bool ok = decode_jpeg_rgb(bytes, rgb, sw, sh);
    if (!ok)
        ok = decode_png_rgb(bytes, rgb, sw, sh);
    if (!ok || sw <= 0 || sh <= 0)
        return NULL;

    if (out_src_w) *out_src_w = sw;
    if (out_src_h) *out_src_h = sh;

    return scale_rgb_to_bitmap(rgb, sw, sh, max_w, max_h, color_mode, max_upscale);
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

bool image_is_cached_locally(const std::string &url)
{
    if (url.empty()) return true;
    if (g_memcache.count(url) != 0) return true;
    if (g_failed_urls.count(url) != 0) return true;
    return storage_has_cached_image(url);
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
