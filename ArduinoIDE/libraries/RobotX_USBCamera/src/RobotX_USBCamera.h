#pragma once
#include <Arduino.h>

// A JPEG snapshot owned by the library. Do not free data.
struct CameraFrame {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    explicit operator bool() const { return data != nullptr && size != 0; }
};

// One USB camera, one consuming task (normally Arduino loop()).
class USBCamera {
public:
    bool begin(); // Auto resolution, 15 FPS
    bool begin(uint8_t fps); // Auto resolution, requested FPS
    bool begin(uint16_t width, uint16_t height, uint8_t fps = 15);
    CameraFrame getFrame(uint32_t timeoutMs = 2000);
    bool available() const;
    bool isConnected() const;
    uint32_t receivedFrames() const; // Accepted JPEG callbacks since boot
    const char* lastError() const; // Startup error, empty on success
};
