#pragma once
#include <Arduino.h>
#include <JPEGDEC.h>

// Byte layout of the decoded image, from left to right, top to bottom.
enum class VisionFormat : uint8_t { GRAY8, RGB888, BGR888 };

// Native JPEGDEC downscaling; dimensions are rounded up at the edges.
enum class VisionScale : uint8_t { FULL = 1, HALF = 2, QUARTER = 4, EIGHTH = 8 };

struct VisionImage {
    uint8_t* data = nullptr;
    uint32_t width = 0, height = 0;
    size_t size = 0, stride = 0;
    uint8_t channels = 0;
    VisionFormat format = VisionFormat::GRAY8;
    explicit operator bool() const { return data != nullptr && size != 0; }

    // Pointer to a row; nullptr for invalid coordinates.
    uint8_t* row(uint32_t y) const {
        return data && y < height ? data + size_t(y) * stride : nullptr;
    }
    // Access a channel by its position in memory. Out of bounds -> 0.
    uint8_t at(uint32_t x, uint32_t y, uint8_t channel = 0) const {
        return data && x < width && y < height && channel < channels
            ? data[size_t(y) * stride + size_t(x) * channels + channel] : 0;
    }
};

// One decoder per consuming task. Do not call concurrently on the same object.
class VisionDecoder {
public:
    VisionDecoder() = default;
    ~VisionDecoder();
    VisionDecoder(const VisionDecoder&) = delete;
    VisionDecoder& operator=(const VisionDecoder&) = delete;

    VisionImage decode(const uint8_t* jpeg, size_t size,
                       VisionFormat format = VisionFormat::GRAY8,
                       VisionScale scale = VisionScale::FULL);
    // Also accepts RobotX_USBCamera::CameraFrame without depending on that library.
    template<class Frame>
    VisionImage decode(const Frame& photo, VisionFormat format = VisionFormat::GRAY8,
                       VisionScale scale = VisionScale::FULL) {
        return decode(photo.data, photo.size, format, scale);
    }
    const char* lastError() const { return error_; }
    int jpegError() const { return jpegError_; }
    uint32_t decodeTimeUs() const { return timeUs_; }
    size_t bufferCapacity() const { return capacity_; }
    void release();

private:
    JPEGDEC jpeg_;
    uint8_t* buffer_ = nullptr;
    size_t capacity_ = 0;
    VisionImage image_;
    const char* error_ = "";
    int jpegError_ = 0;
    uint32_t timeUs_ = 0;
    size_t pixelsWritten_ = 0;
    bool callbackError_ = false;
    static int draw(JPEGDRAW* block);
};
