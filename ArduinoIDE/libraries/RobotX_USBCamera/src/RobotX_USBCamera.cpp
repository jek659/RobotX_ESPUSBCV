#include "RobotX_USBCamera.h"
#include <USB_STREAM.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include <cstring>

namespace {
constexpr size_t CAPACITY = 256 * 1024UL;
uint8_t *usbA = nullptr, *usbB = nullptr, *usbFrame = nullptr;
uint8_t *latest = nullptr, *snapshot = nullptr;
SemaphoreHandle_t mutex = nullptr;
size_t bytes = 0;
uint32_t width = 0, height = 0, sequence = 0, consumed = 0;
uint32_t capturedAt = 0;
bool connected = false, started = false, attempted = false;
const char* errorText = "";

uint8_t* allocate() {
    return static_cast<uint8_t*>(heap_caps_malloc(CAPACITY,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

void onFrame(uvc_frame_t* frame, void*) {
    if (!frame || !frame->data || frame->data_bytes < 4 ||
        frame->data_bytes > CAPACITY) return;
    const auto* data = static_cast<const uint8_t*>(frame->data);
    if (data[0] != 0xff || data[1] != 0xd8) return;
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(20)) != pdTRUE) return;
    memcpy(latest, data, frame->data_bytes);
    bytes = frame->data_bytes;
    width = frame->width;
    height = frame->height;
    capturedAt = millis();
    ++sequence;
    connected = true;
    xSemaphoreGive(mutex);
}

void onState(usb_stream_state_t state, void*) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    connected = (state == STREAM_CONNECTED);
    if (!connected) bytes = 0;
    xSemaphoreGive(mutex);
}

bool pendingFrame() { // Must hold mutex.
    return bytes != 0 && sequence != consumed &&
           uint32_t(millis() - capturedAt) < 3000;
}
}

bool USBCamera::begin() {
    return begin(uint8_t(15));
}

bool USBCamera::begin(uint8_t fps) {
    return begin(FRAME_RESOLUTION_ANY, FRAME_RESOLUTION_ANY, fps);
}

bool USBCamera::begin(uint16_t w, uint16_t h, uint8_t fps) {
    if (started) return true;
    if (attempted) return false; // Driver initialization is one-shot per boot.
    if (!fps) { errorText = "Invalid camera settings"; return false; }
    if (!psramFound()) { errorText = "PSRAM not found"; return false; }
    mutex = xSemaphoreCreateMutex();
    if (!mutex) { errorText = "Mutex allocation failed"; return false; }
    usbA = allocate(); usbB = allocate(); usbFrame = allocate();
    latest = allocate(); snapshot = allocate();
    if (!usbA || !usbB || !usbFrame || !latest || !snapshot) {
        heap_caps_free(usbA); heap_caps_free(usbB); heap_caps_free(usbFrame);
        heap_caps_free(latest); heap_caps_free(snapshot);
        usbA = usbB = usbFrame = latest = snapshot = nullptr;
        vSemaphoreDelete(mutex); mutex = nullptr;
        errorText = "PSRAM allocation failed";
        return false;
    }
    // Preserve configuration and API from the working USB webcam project.
    attempted = true;
    uvc_config_t cfg = {};
    cfg.frame_width = w;
    cfg.frame_height = h;
    cfg.frame_interval = FPS2INTERVAL(fps);
    cfg.xfer_buffer_size = CAPACITY;
    cfg.xfer_buffer_a = usbA;
    cfg.xfer_buffer_b = usbB;
    cfg.frame_buffer_size = CAPACITY;
    cfg.frame_buffer = usbFrame;
    cfg.frame_cb = onFrame;
    cfg.format = UVC_FORMAT_MJPEG;
    esp_err_t err = uvc_streaming_config(&cfg);
    if (err == ESP_OK) err = usb_streaming_state_register(onState, nullptr);
    if (err == ESP_OK) err = usb_streaming_start();
    if (err != ESP_OK) {
        // Do not free buffers a partially started driver might still own.
        errorText = esp_err_to_name(err);
        return false;
    }
    errorText = "";
    started = true;
    return true;
}

CameraFrame USBCamera::getFrame(uint32_t timeoutMs) {
    if (!started) return {};
    const uint32_t start = millis();
    do {
        if (xSemaphoreTake(mutex, 0) == pdTRUE) {
            if (pendingFrame()) {
                memcpy(snapshot, latest, bytes);
                CameraFrame result;
                result.data = snapshot;
                result.size = bytes;
                result.width = width;
                result.height = height;
                consumed = sequence;
                xSemaphoreGive(mutex);
                return result;
            }
            xSemaphoreGive(mutex);
        }
        if (uint32_t(millis() - start) >= timeoutMs) break;
        delay(1);
    } while (true);
    return {};
}

bool USBCamera::available() const {
    if (!started || xSemaphoreTake(mutex, 0) != pdTRUE) return false;
    bool ready = pendingFrame();
    xSemaphoreGive(mutex);
    return ready;
}

bool USBCamera::isConnected() const {
    if (!started) return false;
    xSemaphoreTake(mutex, portMAX_DELAY);
    bool result = connected;
    xSemaphoreGive(mutex);
    return result;
}

const char* USBCamera::lastError() const { return errorText; }

uint32_t USBCamera::receivedFrames() const {
    if (!started) return 0;
    xSemaphoreTake(mutex, portMAX_DELAY);
    const uint32_t result = sequence;
    xSemaphoreGive(mutex);
    return result;
}
