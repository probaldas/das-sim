// esp_new_jpeg's decoder calls, done with macOS's ImageIO. See esp_jpeg_dec.h.
#include "esp_jpeg_dec.h"

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
struct Decoder {
  jpeg_pixel_format_t format;
  int width = 0, height = 0;
};
}  // namespace

extern "C" {

void* jpeg_calloc_align(size_t size, int aligned) {
  void* p = nullptr;
  if (posix_memalign(&p, aligned < 16 ? 16 : aligned, size)) return nullptr;
  std::memset(p, 0, size);
  return p;
}
void jpeg_free_align(void* data) { std::free(data); }

jpeg_error_t jpeg_dec_open(jpeg_dec_config_t* config, jpeg_dec_handle_t* out) {
  if (!config || !out || config->scale.width || config->clipper.width || config->rotate || config->block_enable)
    return JPEG_ERR_INVALID_PARAM;
  *out = new Decoder{config->output_type};
  return JPEG_ERR_OK;
}

// Reads the size from the JPEG's own frame header, and refuses progressive
// files, as the real decoder does.
jpeg_error_t jpeg_dec_parse_header(jpeg_dec_handle_t handle, jpeg_dec_io_t* io, jpeg_dec_header_info_t* info) {
  auto* d = static_cast<Decoder*>(handle);
  const uint8_t* p = io->inbuf;
  const int n = io->inbuf_len;
  if (!d || !p || n < 4 || p[0] != 0xFF || p[1] != 0xD8) return JPEG_ERR_BAD_DATA;
  for (int i = 2; i + 9 < n;) {
    if (p[i] != 0xFF) return JPEG_ERR_BAD_DATA;
    const uint8_t m = p[i + 1];
    if (m == 0xFF) {
      ++i;
      continue;
    }
    if (m == 0xC2) return JPEG_ERR_UNSUPPORT_STD;
    if (m == 0xC0 || m == 0xC1) {
      d->height = info->height = uint16_t(p[i + 5] << 8 | p[i + 6]);
      d->width = info->width = uint16_t(p[i + 7] << 8 | p[i + 8]);
      return JPEG_ERR_OK;
    }
    i += 2 + (p[i + 2] << 8 | p[i + 3]);
  }
  return JPEG_ERR_NO_MORE_DATA;
}

jpeg_error_t jpeg_dec_get_outbuf_len(jpeg_dec_handle_t handle, int* len) {
  auto* d = static_cast<Decoder*>(handle);
  *len = d->width * d->height * (d->format == JPEG_PIXEL_FORMAT_RGB888 ? 3 : 2);
  return JPEG_ERR_OK;
}

jpeg_error_t jpeg_dec_process(jpeg_dec_handle_t handle, jpeg_dec_io_t* io) {
  auto* d = static_cast<Decoder*>(handle);
  if (!d || !d->width || !io->outbuf) return JPEG_ERR_INVALID_PARAM;
  CFDataRef data = CFDataCreateWithBytesNoCopy(nullptr, io->inbuf, io->inbuf_len, kCFAllocatorNull);
  CGImageSourceRef source = CGImageSourceCreateWithData(data, nullptr);
  CGImageRef image = source ? CGImageSourceCreateImageAtIndex(source, 0, nullptr) : nullptr;
  jpeg_error_t result = JPEG_ERR_BAD_DATA;
  if (image && int(CGImageGetWidth(image)) == d->width && int(CGImageGetHeight(image)) == d->height) {
    std::vector<uint8_t> rgba(size_t(d->width) * d->height * 4);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(rgba.data(), d->width, d->height, 8, d->width * 4, space,
                                             kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
    CGContextDrawImage(ctx, CGRectMake(0, 0, d->width, d->height), image);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    uint8_t* out = io->outbuf;
    for (size_t i = 0; i < rgba.size(); i += 4) {
      const uint8_t r = rgba[i], g = rgba[i + 1], b = rgba[i + 2];
      if (d->format == JPEG_PIXEL_FORMAT_RGB888) {
        *out++ = r;
        *out++ = g;
        *out++ = b;
        continue;
      }
      const uint16_t v = uint16_t((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
      const uint8_t hi = v >> 8, lo = v & 0xFF;
      *out++ = d->format == JPEG_PIXEL_FORMAT_RGB565_BE ? hi : lo;
      *out++ = d->format == JPEG_PIXEL_FORMAT_RGB565_BE ? lo : hi;
    }
    io->out_size = int(out - io->outbuf);
    io->inbuf_remain = 0;
    result = JPEG_ERR_OK;
  }
  if (image) CGImageRelease(image);
  if (source) CFRelease(source);
  CFRelease(data);
  return result;
}

jpeg_error_t jpeg_dec_close(jpeg_dec_handle_t handle) {
  delete static_cast<Decoder*>(handle);
  return JPEG_ERR_OK;
}

}  // extern "C"
