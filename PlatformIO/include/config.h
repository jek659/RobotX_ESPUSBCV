#pragma once

#define CAMERA_WIDTH 640
#define CAMERA_HEIGHT 480
#define CAMERA_FPS 15      // Confirmed USB camera mode
#define DECODE_SCALE VisionScale::HALF  // FULL for comparison
#define PROCESS_FPS 5      // Maximum decoding / processing rate
#define OUTPUT_WIDTH 320
#define OUTPUT_HEIGHT 240

#define WIFI_SSID "ESP32-CV"
#define WIFI_PASSWORD "12345678"

static_assert(CAMERA_FPS > 0 && CAMERA_FPS <= 30, "Invalid camera FPS");
static_assert(PROCESS_FPS > 0 && PROCESS_FPS <= 30, "Invalid processing FPS");
