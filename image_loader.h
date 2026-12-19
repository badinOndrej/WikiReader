#ifndef WIKI_READER_IMAGE_LOADER_H
#define WIKI_READER_IMAGE_LOADER_H

#include "inkview.h"

#include <cstdint>
#include <string>
#include <vector>

struct DecodedGifFrame
{
    ibitmap *bmp;
    int delay_ms;

    DecodedGifFrame() : bmp(NULL), delay_ms(100) {}
};

// Streaming GIF87a/GIF89a player: indexes all frames in O(file size) with zero upfront LZW decode,
// keeps only a single composited canvas in RAM, and decodes one frame at a time on demand.
// Handles 200+ / 700+ frame Wikipedia animations smoothly on e-readers!
class GifPlayer
{
public:
    GifPlayer();
    ~GifPlayer();

    // Caller must keep `bytes` alive & unmodified until close() is called.
    bool open(const std::vector<uint8_t> &bytes);
    void close();

    bool is_open() const { return !frames_.empty() && data_ != NULL; }
    int frame_count() const { return (int)frames_.size(); }
    int current_frame() const { return cur_idx_; }
    int current_delay_ms() const;
    int width() const { return canvas_w_; }
    int height() const { return canvas_h_; }

    bool next_frame();
    bool seek_frame(int target_idx);

    // Scales the currently composited frame to a 24-bit RGB ibitmap (caller owns & free()s).
    // When fast_scale is true, uses a fast integer nearest-neighbor pass for smooth animated playback.
    ibitmap *render_current(int max_w, int max_h, bool color_mode, double max_upscale,
                            bool fast_scale = false) const;

private:
    struct FrameMeta
    {
        size_t img_offset; // offset of 0x2C image descriptor
        int disposal;
        bool has_trans;
        uint8_t trans_idx;
        int delay_ms;
    };

    void apply_pending_disposal();
    bool decode_frame_into_canvas(int idx);

    const std::vector<uint8_t> *data_;
    int canvas_w_;
    int canvas_h_;
    std::vector<uint8_t> gct_;
    std::vector<FrameMeta> frames_;

    int cur_idx_;
    std::vector<uint8_t> canvas_;
    std::vector<uint8_t> prev_canvas_;
    int pending_disposal_;
    int pending_left_;
    int pending_top_;
    int pending_fw_;
    int pending_fh_;
};

// Returns true if bytes begin with a GIF87a or GIF89a header.
bool is_gif_image(const std::vector<uint8_t> &bytes);

// Decode JPEG, PNG, or GIF (first frame) bytes into a scaled 24-bit RGB ibitmap suitable for DrawBitmap().
// If color_mode is false, converts pixels to BT.601 luminance grayscale.
// max_upscale caps upscaling factor (1.0 = never upscale; e.g. 8.0 for full-screen zoom).
// Optional out_src_w/out_src_h receive the original decoded image dimensions.
// Caller owns returned pointer (free() when done). Returns NULL on failure.
ibitmap *decode_and_scale_image(const std::vector<uint8_t> &bytes, int max_w, int max_h,
                                bool color_mode = true, double max_upscale = 1.0,
                                int *out_src_w = NULL, int *out_src_h = NULL);

// Decode frames of a GIF into scaled bitmaps (used by tests / small animations).
bool decode_gif_animation(const std::vector<uint8_t> &bytes, int max_w, int max_h,
                          bool color_mode, double max_upscale,
                          std::vector<DecodedGifFrame> &out_frames,
                          int *out_src_w = NULL, int *out_src_h = NULL,
                          int max_frames = 96);

// Simple in-memory bitmap cache for the currently open article.
void image_memcache_clear();
bool image_is_cached_locally(const std::string &url);
ibitmap *image_memcache_get_or_load(const std::string &url, int max_w, int max_h,
                                    bool allow_network, bool color_mode);

#endif // WIKI_READER_IMAGE_LOADER_H
