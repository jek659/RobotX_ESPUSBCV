#pragma once
#include <Arduino.h>
#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>
#include <esp_http_server.h>
#include <freertos/semphr.h>
#include <cstring>

#ifndef SNAPSHOT_CAPACITY
#define SNAPSHOT_CAPACITY (256 * 1024)
#endif

namespace RobotXSnapshotDetail {
static uint8_t* buffer = nullptr;
static SemaphoreHandle_t mutex = nullptr;
static httpd_handle_t server = nullptr;
static size_t bytes = 0;
static bool requested = false;
static bool tooLarge = false;
static const char* mime = "image/jpeg";

static void put16(uint8_t* p, uint16_t v) {
    p[0] = v; p[1] = v >> 8;
}
static void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = v >> (8*i);
}

// Call only from the image-producing task. Never wait for the network.
static bool takeRequest() {
    if (!mutex || xSemaphoreTake(mutex, 0) != pdTRUE) return false;
    if (requested) return true;
    xSemaphoreGive(mutex);
    return false;
}
static void finish(size_t size, const char* type, bool oversized = false) {
    bytes = size;
    mime = type;
    tooLarge = oversized;
    requested = false;
    xSemaphoreGive(mutex);
}

// Top-down BMP: 8-bit grayscale with palette or 24-bit BGR.
// Source stride can exceed width*channels, e.g. after crop().
static void updatePixels(const uint8_t* data, uint32_t w, uint32_t h,
                         size_t stride, size_t size, uint8_t channels,
                         bool rgb) {
    if (!data || !w || !h || w > 65535 || h > 65535 ||
        (channels != 1 && channels != 3)) return;
    const size_t rowBytes = size_t(w)*channels;
    if (stride < rowBytes || size < rowBytes ||
        size_t(h-1) > (size-rowBytes)/stride) return;
    if (!takeRequest()) return;

    const size_t pitch = (rowBytes + 3) & ~size_t(3);
    const size_t offset = channels == 1 ? 1078 : 54;
    if (SNAPSHOT_CAPACITY < offset ||
        h > (SNAPSHOT_CAPACITY-offset)/pitch) {
        finish(0, "image/bmp", true);
        return;
    }
    const size_t total = offset + pitch*h;
    memset(buffer, 0, offset);
    buffer[0] = 'B'; buffer[1] = 'M';
    put32(buffer+2, total);
    put32(buffer+10, offset);
    put32(buffer+14, 40);
    put32(buffer+18, w);
    put32(buffer+22, uint32_t(-int32_t(h)));
    put16(buffer+26, 1);
    put16(buffer+28, channels*8);
    put32(buffer+34, pitch*h);
    if (channels == 1) {
        put32(buffer+46, 256);
        for (int i=0; i<256; ++i) {
            uint8_t* p = buffer+54+i*4;
            p[0]=p[1]=p[2]=uint8_t(i);
        }
    }
    for (uint32_t y=0; y<h; ++y) {
        const uint8_t* src = data+size_t(y)*stride;
        uint8_t* dst = buffer+offset+size_t(y)*pitch;
        if (channels == 3 && rgb) {
            for (uint32_t x=0; x<w; ++x) {
                dst[3*x]=src[3*x+2];
                dst[3*x+1]=src[3*x+1];
                dst[3*x+2]=src[3*x];
            }
        } else {
            memcpy(dst, src, rowBytes);
        }
        memset(dst+rowBytes, 0, pitch-rowBytes);
    }
    finish(total, "image/bmp");
}

static esp_err_t handler(httpd_req_t* req) {
    static uint32_t last = millis()-500;
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (uint32_t(millis()-last)<500) {
        httpd_resp_set_status(req,"429 Too Many Requests");
        return httpd_resp_sendstr(req,"Wait 500 ms");
    }
    last = millis();
    xSemaphoreTake(mutex, portMAX_DELAY);
    bytes=0; tooLarge=false; requested=true;
    xSemaphoreGive(mutex);
    const uint32_t start = millis();
    while (uint32_t(millis()-start)<1500) {
        xSemaphoreTake(mutex, portMAX_DELAY);
        const size_t size = bytes;
        const bool oversized = tooLarge;
        const char* type = mime;
        xSemaphoreGive(mutex);
        // HTTP server runs handlers serially. Producer cannot overwrite the
        // buffer until a new request sets requested=true.
        if (size) {
            httpd_resp_set_type(req, type);
            return httpd_resp_send(req, (const char*)buffer, size);
        }
        if (oversized) {
            httpd_resp_set_status(req,"413 Payload Too Large");
            return httpd_resp_sendstr(req,"Increase SNAPSHOT_CAPACITY or reduce image scale");
        }
        delay(10);
    }
    xSemaphoreTake(mutex, portMAX_DELAY);
    requested=false; bytes=0; tooLarge=false;
    xSemaphoreGive(mutex);
    httpd_resp_set_status(req,"503 Service Unavailable");
    return httpd_resp_sendstr(req,"Camera timeout");
}
} // namespace RobotXSnapshotDetail

inline void snapshotUpdate(const CameraFrame& photo) {
    using namespace RobotXSnapshotDetail;
    if (!photo || !takeRequest()) return;
    if (photo.size > SNAPSHOT_CAPACITY) {
        finish(0,"image/jpeg",true);
        return;
    }
    memcpy(buffer,photo.data,photo.size);
    finish(photo.size,"image/jpeg");
}
inline void snapshotUpdate(const VisionImage& im) {
    if (!im) return;
    if (im.format == VisionFormat::GRAY8 && im.channels == 1)
        RobotXSnapshotDetail::updatePixels(im.data,im.width,im.height,im.stride,im.size,1,false);
    else if (im.channels == 3 && (im.format == VisionFormat::RGB888 || im.format == VisionFormat::BGR888))
        RobotXSnapshotDetail::updatePixels(im.data,im.width,im.height,im.stride,im.size,3,im.format==VisionFormat::RGB888);
}
inline void snapshotUpdate(const CVImage& im) {
    RobotXSnapshotDetail::updatePixels(im.data,im.width,im.height,im.stride,im.size,1,false);
}
// Optional color-view support: no dependency on CVColorImage or CVColorOrder
// names, which are absent from older RobotX_CV2 releases.
template<class Image>
inline auto snapshotUpdate(const Image& im)
    -> decltype((void)(im.order == decltype(im.order)::RGB)) {
    RobotXSnapshotDetail::updatePixels(im.data, im.width, im.height,
        im.stride, im.size, 3, im.order == decltype(im.order)::RGB);
}

// Call once from setup() or from the producer loop after Wi-Fi connects.
inline bool snapshotBegin() {
    using namespace RobotXSnapshotDetail;
    if (server) return true;
    buffer = (uint8_t*)ps_malloc(SNAPSHOT_CAPACITY);
    mutex = xSemaphoreCreateMutex();
    if (buffer && mutex) {
        httpd_config_t config = HTTPD_DEFAULT_CONFIG();
        config.core_id=0;
        config.task_priority=2;
        config.max_open_sockets=2;
        config.max_uri_handlers=1;
        config.lru_purge_enable=true;
        config.recv_wait_timeout=2;
        config.send_wait_timeout=2;
        if (httpd_start(&server,&config)==ESP_OK) {
            httpd_uri_t route = {};
            route.uri="/get_snapshot";
            route.method=HTTP_GET;
            route.handler=handler;
            if (httpd_register_uri_handler(server,&route)==ESP_OK) return true;
            httpd_stop(server);
        }
    }
    server=nullptr;
    if (buffer) free(buffer);
    if (mutex) vSemaphoreDelete(mutex);
    buffer=nullptr; mutex=nullptr;
    return false;
}
