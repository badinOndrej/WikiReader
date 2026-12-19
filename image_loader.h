#ifndef WIKI_READER_IMAGE_LOADER_H
#define WIKI_READER_IMAGE_LOADER_H

#include "inkview.h"

#include <cstdint>
#include <string>
#include <vector>

// Decode JPEG or PNG bytes into a scaled 24-bit RGB ibitmap suitable for DrawBitmap().
// If color_mode is false, converts pixels to BT.601 luminance grayscale.
// Caller owns returned pointer (free() when done). Returns NULL on failure.
ibitmap *decode_and_scale_image(const std::vector<uint8_t> &bytes, int max_w, int max_h, bool color_mode = true);

// Simple in-memory bitmap cache for the currently open article.
void image_memcache_clear();
ibitmap *image_memcache_get_or_load(const std::string &url, int max_w, int max_h,
                                    bool allow_network, bool color_mode);

#endif // WIKI_READER_IMAGE_LOADER_H
