#pragma once
#include <stddef.h>
#include <stdint.h>

// Non-owning, writable GRAY8 view. A cropped view retains the parent stride.
struct CVImage {
    uint8_t* data = nullptr;
    uint32_t width = 0, height = 0;
    size_t stride = 0, size = 0;
    CVImage() = default;
    CVImage(uint8_t* pixels, uint32_t w, uint32_t h, size_t rowStride, size_t bytes)
        : data(pixels), width(w), height(h), stride(rowStride), size(bytes) {}
    // Compatible with RobotX_Vision::VisionImage; no dependency on its header.
    template<class Image> CVImage(const Image& im)
        : CVImage(im.channels == 1 ? im.data : nullptr, im.width, im.height, im.stride, im.size) {}
    explicit operator bool() const;
    uint8_t* row(uint32_t y) const { return data && y < height ? data + size_t(y)*stride : nullptr; }
    uint8_t at(uint32_t x, uint32_t y) const { return data && x < width && y < height ? row(y)[x] : 0; }
};

struct CVPoint { uint16_t x, y; };
struct CVRect { uint32_t x, y, width, height; };
struct CVCenter {
    bool found = false;
    float x = 0, y = 0;
    uint32_t area = 0;
    explicit operator bool() const { return found; }
};
struct CVContour {
    CVRect box;                 // inclusive pixel extent expressed as x,y,width,height
    CVCenter center;            // centroid and area of foreground component
    uint32_t pointOffset = 0;   // offset in CVContours.points
    uint32_t pointCount = 0;    // number of boundary pixels, not perimeter length
};
struct CVContours {
    const CVContour* data = nullptr;
    const CVPoint* points = nullptr;
    uint32_t count = 0, pointCount = 0;
    bool ok = false, truncated = false;
    explicit operator bool() const { return ok; }
    const CVContour& operator[](size_t i) const { return data[i]; } // i < count
};

// RGB/BGR view, independent of RobotX_Vision. No pixel copy.
enum class CVColorOrder : uint8_t { RGB, BGR };
struct CVColorImage {
    const uint8_t* data = nullptr;
    uint32_t width = 0, height = 0;
    size_t stride = 0, size = 0;
    CVColorOrder order = CVColorOrder::RGB;
    CVColorImage() = default;
    CVColorImage(const uint8_t* p, uint32_t w, uint32_t h, size_t st, size_t n,
                 CVColorOrder o = CVColorOrder::RGB)
        : data(p), width(w), height(h), stride(st), size(n), order(o) {}
    template<class Image> CVColorImage(const Image& im)
        : CVColorImage(im.channels == 3 && (im.format == decltype(im.format)::RGB888 ||
          im.format == decltype(im.format)::BGR888) ? im.data : nullptr,
          im.width, im.height, im.stride, im.size,
          im.format == decltype(im.format)::BGR888 ? CVColorOrder::BGR : CVColorOrder::RGB) {}
    explicit operator bool() const;
};
enum class CVColor : uint8_t { RED, ORANGE, YELLOW, GREEN, CYAN, BLUE, MAGENTA, WHITE, BLACK, GRAY };
// Hue degrees 0..359; saturation and value 0..255. Hue wraps if hMin > hMax.
struct CVHSVRange { uint16_t hMin,hMax; uint8_t sMin,sMax,vMin,vMax; };
struct CVColorResult {
    bool ok = false, found = false;
    float percent = 0;
    uint32_t matched = 0, total = 0;
    explicit operator bool() const { return ok && found; }
};
struct CVPointF { float x=0, y=0; };
enum class CVArucoDictionary : uint8_t { DICT_4X4_50, DICT_5X5_50, DICT_6X6_50 };
struct CVArucoMarker {
    int id = -1;
    CVPointF corners[4]; // canonical marker TL, TR, BR, BL (clockwise)
    CVPointF center;     // intersection of diagonals (perspective-correct)
    uint8_t bitErrors = 0;
};
struct CVArucoResult {
    const CVArucoMarker* data = nullptr;
    uint16_t count = 0;
    bool ok = false, truncated = false;
    explicit operator bool() const { return ok && count != 0; }
    const CVArucoMarker& operator[](size_t i) const { return data[i]; }
};

// One instance per processing task. Not thread-safe.
class RobotX_CV2 {
public:
    RobotX_CV2() = default;
    ~RobotX_CV2();
    RobotX_CV2(const RobotX_CV2&) = delete;
    RobotX_CV2& operator=(const RobotX_CV2&) = delete;

    // In-place: pixel >= level becomes white, otherwise black; inverse swaps them.
    bool threshold(CVImage image, uint8_t level = 128, bool inverse = false);
    bool invert(CVImage image);
    // No copy. Invalid/out-of-bounds rectangles are rejected.
    CVImage crop(CVImage image, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    // Square box filter, radius 0..8 (1 = 3x3), replicated borders.
    bool blur(CVImage image, uint8_t radius = 1);
    bool erode(CVImage image, uint8_t radius = 1);
    bool dilate(CVImage image, uint8_t radius = 1);
    // Sobel L1 magnitude (|Gx|+|Gy|), clamped to 255, zero border.
    bool sobel(CVImage image);
    // Foreground is pixel >= level. Does not modify input.
    CVCenter findCenter(CVImage image, uint8_t level = 128);
    // Connected components, 4/8 neighbors, plus unordered boundary pixels.
    // Returned storage lasts until next findContours(), release(), or destruction.
    CVContours findContours(CVImage image, uint32_t minArea = 1,
                            uint8_t level = 128, uint8_t connectivity = 8,
                            uint16_t maxContours = 32);
    // ROI uses half-open pixel coordinates [x1,x2) and [y1,y2). Input unchanged.
    CVColorResult detectColor(CVColorImage image, int x1,int y1,int x2,int y2,
                              CVColor color, float minPercent = 50.0f);
    CVColorResult detectColor(CVColorImage image, int x1,int y1,int x2,int y2,
                              CVHSVRange range, float minPercent = 50.0f);
    // Lightweight ArUco: one-bit black border, global Otsu, perspective sampling.
    // Results valid until next detectAruco(), release() or destruction.
    // Invalidates prior findContours() result. Input unchanged.
    CVArucoResult detectAruco(CVImage image,
        CVArucoDictionary dictionary = CVArucoDictionary::DICT_4X4_50,
        uint16_t minSide = 24, uint8_t maxBitErrors = 0, uint16_t maxMarkers = 16);
    const char* lastError() const { return error_; }
    void release();
private:
    uint8_t* scratch_ = nullptr;
    uint32_t* queue_ = nullptr;
    uint8_t* visited_ = nullptr;
    CVPoint* points_ = nullptr;
    CVContour* contours_ = nullptr;
    size_t scratchCap_ = 0, queueCap_ = 0, visitedCap_ = 0, pointsCap_ = 0, contoursCap_ = 0;
    CVPoint* arucoHull_ = nullptr;
    CVArucoMarker* markers_ = nullptr;
    size_t hullCap_ = 0, markersCap_ = 0;
    const char* error_ = "";
    bool check(CVImage image);
    bool ensure(void*& ptr, size_t& capacity, size_t bytes);
    bool morphology(CVImage image, uint8_t radius, bool maximum);
};
