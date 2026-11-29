#include "RobotX_Vision.h"
#include <esp_heap_caps.h>
#include <limits.h>
#include <string.h>

VisionDecoder::~VisionDecoder() { release(); }

void VisionDecoder::release() {
    heap_caps_free(buffer_);
    buffer_ = nullptr;
    capacity_ = 0;
    image_ = VisionImage{};
}

VisionImage VisionDecoder::decode(const uint8_t* data, size_t size, VisionFormat format, VisionScale scale) {
    const uint32_t started = micros();
    // Any call invalidates the previous image view, including on error.
    image_ = VisionImage{};
    error_ = "";
    jpegError_ = 0;
    timeUs_ = 0;
    callbackError_ = false;
    pixelsWritten_ = 0;
    if (!data || size < 4 || size > INT_MAX) {
        error_ = "Empty or invalid JPEG buffer";
        return {};
    }
    if (format != VisionFormat::GRAY8 && format != VisionFormat::RGB888 &&
        format != VisionFormat::BGR888) {
        error_ = "Unsupported output format";
        return {};
    }
    int options = 0;
    unsigned divisor = 1;
    switch (scale) {
        case VisionScale::FULL: break;
        case VisionScale::HALF: options = JPEG_SCALE_HALF; divisor = 2; break;
        case VisionScale::QUARTER: options = JPEG_SCALE_QUARTER; divisor = 4; break;
        case VisionScale::EIGHTH: options = JPEG_SCALE_EIGHTH; divisor = 8; break;
        default: error_ = "Unsupported decode scale"; return {};
    }
    // JPEGDEC uses a non-const pointer for read-only RAM input.
    if (!jpeg_.openRAM(const_cast<uint8_t*>(data), int(size), draw)) {
        jpegError_ = jpeg_.getLastError();
        jpeg_.close();
        error_ = "Cannot open JPEG";
        return {};
    }
    const int sourceW = jpeg_.getWidth(), sourceH = jpeg_.getHeight();
    const uint8_t channels = format == VisionFormat::GRAY8 ? 1 : 3;
    if (sourceW <= 0 || sourceH <= 0 || sourceW > 4096 || sourceH > 4096) {
        jpeg_.close();
        error_ = "Invalid or unsupported image dimensions";
        return {};
    }
    const uint32_t w = (uint32_t(sourceW) + divisor - 1) / divisor;
    const uint32_t h = (uint32_t(sourceH) + divisor - 1) / divisor;
    const size_t stride = size_t(w) * channels;
    const size_t bytes = stride * size_t(h);
    if (capacity_ < bytes) {
        // Free old buffer first to avoid allocating two full images at once.
        release();
        buffer_ = static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!buffer_) {
            jpeg_.close();
            error_ = "Not enough PSRAM for decoded image";
            return {};
        }
        capacity_ = bytes;
    }
    image_.data = buffer_;
    image_.width = w;
    image_.height = h;
    image_.channels = channels;
    image_.format = format;
    image_.stride = stride;
    image_.size = bytes;
    // openRAM resets decoder configuration, so set options after opening.
    jpeg_.setUserPointer(this);
    jpeg_.setPixelType(channels == 1 ? EIGHT_BIT_GRAYSCALE : RGB8888);
    // Bound temporary output blocks; no full-size RGBA intermediate buffer.
    jpeg_.setMaxOutputSize(4);
    const bool ok = jpeg_.decode(0, 0, options) != 0;
    jpegError_ = jpeg_.getLastError();
    jpeg_.close();
    timeUs_ = micros() - started;
    if (!ok || jpegError_ != JPEG_SUCCESS || callbackError_ ||
        pixelsWritten_ != size_t(w) * size_t(h)) {
        image_ = VisionImage{};
        error_ = "JPEG decoding failed or incomplete image";
        return {};
    }
    return image_;
}

int VisionDecoder::draw(JPEGDRAW* b) {
    if (!b || !b->pUser) return 0;
    auto& self = *static_cast<VisionDecoder*>(b->pUser);
    const auto& im = self.image_;
    const int expectedBpp = im.channels == 1 ? 8 : 32;
    if (!im || !b->pPixels || b->iBpp != expectedBpp || b->x < 0 || b->y < 0 ||
        b->iWidth <= 0 || b->iHeight <= 0 || b->iWidthUsed <= 0 ||
        b->iWidthUsed > b->iWidth || uint32_t(b->x) >= im.width || uint32_t(b->y) >= im.height) {
        self.callbackError_ = true;
        return 0;
    }
    const size_t width = min(size_t(b->iWidthUsed), size_t(im.width - b->x));
    const size_t height = min(size_t(b->iHeight), size_t(im.height - b->y));
    const size_t srcStride = size_t(b->iWidth) * (expectedBpp / 8);
    const auto* src = reinterpret_cast<const uint8_t*>(b->pPixels);
    for (size_t y = 0; y < height; ++y) {
        const uint8_t* s = src + y * srcStride;
        uint8_t* d = im.data + (size_t(b->y) + y) * im.stride + size_t(b->x) * im.channels;
        if (im.channels == 1) {
            memcpy(d, s, width);
        } else {
            // JPEGDEC 1.7.0 RGB8888 stores R,G,B,A on little-endian ESP32-S3.
            for (size_t x = 0; x < width; ++x, s += 4, d += 3) {
                d[0] = s[im.format == VisionFormat::RGB888 ? 0 : 2];
                d[1] = s[1];
                d[2] = s[im.format == VisionFormat::RGB888 ? 2 : 0];
            }
        }
    }
    self.pixelsWritten_ += width * height;
    return 1;
}
