#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>
#include <esp_heap_caps.h>
#include <string.h>
#include "config.h"
#include "gray_resize.h"
#include "web_page.h"

USBCamera camera;
VisionDecoder vision;
RobotX_CV2 cv;
uint8_t requestedMode=0, requestedLevel=128, currentMode=0;
uint32_t cvUs=0, objectCount=0;
CVCenter center;
CVRect box={0,0,0,0};
bool cvOK=true, truncated=false;
WebServer server(80);
uint8_t requestedColor=0, requestedDictionary=0, outputChannels=1;
uint8_t requestedPercent=60;
int roiX1=80, roiY1=60, roiX2=240, roiY2=180;
String markerJson="[]", colorInfo="", roiInfo="";


constexpr size_t GRAY_BYTES = size_t(OUTPUT_WIDTH) * OUTPUT_HEIGHT;
constexpr uint32_t PERIOD_MS = (1000 + PROCESS_FPS - 1) / PROCESS_FPS;
uint8_t* gray = nullptr;
uint32_t frameId = 0, lastFrame = 0, lastAttempt = 0;
uint32_t sourceW = 0, sourceH = 0, decodeUs = 0, resizeUs = 0;
uint32_t lastStats = 0, previousReceived = 0, previousProcessed = 0;
float usbFPS = 0, cvFPS = 0;
bool cameraStarted = false;
const char* problem = "Waiting for camera";

// All CV and HTTP work happens in loop(), not in the USB callback.
void updateImage() {
    if (!cameraStarted || !gray || millis() - lastAttempt < PERIOD_MS) return;
    if (!camera.available()) return;
    lastAttempt = millis();
    CameraFrame photo = camera.getFrame(0);
    if (!photo) return;

    const bool colorMode = requestedMode == 11;
    VisionImage image = vision.decode(photo, colorMode ? VisionFormat::RGB888 : VisionFormat::GRAY8, DECODE_SCALE);
    if (!image) {
        problem = vision.lastError();
        Serial.printf("Decode error: %s (JPEGDEC %d)\n", problem, vision.jpegError());
        return;
    }

    markerJson="[]"; colorInfo=""; roiInfo="";
    outputChannels = colorMode ? 3 : 1;
    if (colorMode) {
        currentMode=requestedMode; center=CVCenter(); box={0,0,0,0}; objectCount=0; truncated=false;
        uint32_t t = micros();
        if (image.width==OUTPUT_WIDTH && image.height==OUTPUT_HEIGHT && image.stride==OUTPUT_WIDTH*3) {
            memcpy(gray,image.data,GRAY_BYTES*3); resizeUs=0;
        } else {
            for (int y=0;y<OUTPUT_HEIGHT;++y) for(int x=0;x<OUTPUT_WIDTH;++x) {
                const uint8_t* src=image.row(uint32_t(y)*image.height/OUTPUT_HEIGHT)+3*(uint32_t(x)*image.width/OUTPUT_WIDTH);
                memcpy(gray+3*(y*OUTPUT_WIDTH+x),src,3);
            }
            resizeUs=micros()-t;
        }
        t=micros();
        CVColorImage rgb(gray,OUTPUT_WIDTH,OUTPUT_HEIGHT,OUTPUT_WIDTH*3,GRAY_BYTES*3);
        CVColorResult color=cv.detectColor(rgb,roiX1,roiY1,roiX2,roiY2,static_cast<CVColor>(requestedColor),requestedPercent);
        cvOK=color.ok;
        colorInfo=String(color.percent,1)+","+(color.found?"1":"0")+","+String(color.matched)+","+String(color.total);
        roiInfo=String(roiX1)+","+String(roiY1)+","+String(roiX2)+","+String(roiY2);
        cvUs=micros()-t;
        decodeUs=vision.decodeTimeUs(); sourceW=photo.width; sourceH=photo.height;
        lastFrame=millis(); ++frameId; problem="Waiting for new frame";
        return;
    }
    // Crop uses a non-owning view of the decoder buffer.
    CVImage view(image);
    uint32_t tCV=micros();
    if (requestedMode == 3) {
        CVImage roi = cv.crop(view, view.width/4, view.height/4, view.width/2, view.height/2);
        if (roi) view = roi;
    }
    const uint32_t cropUs = micros()-tCV;
    // This is the actual image in memory, before the browser receives it.
    if (view.width == OUTPUT_WIDTH && view.height == OUTPUT_HEIGHT &&
        view.stride == OUTPUT_WIDTH && view.size == GRAY_BYTES) {
        // Preserve the last published frame even if a later decode fails.
        memcpy(gray, view.data, GRAY_BYTES);
        resizeUs = 0; // no resize (only snapshot copy)
    } else {
        uint32_t t = micros();
        resizeGray(view.data, view.width, view.height, view.stride,
                   gray, OUTPUT_WIDTH, OUTPUT_HEIGHT);
        resizeUs = micros() - t;
    }
    CVImage output(gray, OUTPUT_WIDTH, OUTPUT_HEIGHT, OUTPUT_WIDTH, GRAY_BYTES);
    currentMode=requestedMode; center=CVCenter(); box={0,0,0,0}; objectCount=0; cvOK=true; truncated=false;
    tCV=micros();
    switch (currentMode) {
        case 1: cvOK=cv.threshold(output,requestedLevel); break;
        case 2: cvOK=cv.invert(output); break;
        case 4: cvOK=cv.blur(output,2); break;
        case 5: cvOK=cv.threshold(output,requestedLevel) && cv.erode(output); break;
        case 6: cvOK=cv.threshold(output,requestedLevel) && cv.dilate(output); break;
        case 7: cvOK=cv.sobel(output); break;
        case 8: {
            cvOK=cv.threshold(output,requestedLevel);
            if (cvOK) {
                CVContours objects=cv.findContours(output,30);
                cvOK=bool(objects); objectCount=objects.count; truncated=objects.truncated;
                // Report the largest of the returned components.
                for (uint32_t i=0;i<objects.count;++i) if(objects[i].center.area>center.area) {
                    center=objects[i].center; box=objects[i].box;
                }
            }
            break;
        }
        case 9: cvOK=cv.threshold(output,requestedLevel); if(cvOK)center=cv.findCenter(output); break;
        case 10: {
            auto markers=cv.detectAruco(output,static_cast<CVArucoDictionary>(requestedDictionary));
            cvOK=markers.ok; objectCount=markers.count; truncated=markers.truncated;
            markerJson="[";
            for (unsigned i=0;i<markers.count;++i) {
                const auto& m=markers[i];
                if(i) markerJson+=",";
                markerJson+="["+String(m.id)+","+String(m.center.x,1)+","+String(m.center.y,1);
                for(int j=0;j<4;++j) markerJson+=","+String(m.corners[j].x,1)+","+String(m.corners[j].y,1);
                markerJson+="]";
            }
            markerJson+="]";
            break;
        }
    }
    cvUs=micros()-tCV+(currentMode==3?cropUs:0);
    decodeUs = vision.decodeTimeUs();
    sourceW = photo.width;
    sourceH = photo.height;
    lastFrame = millis();
    ++frameId;
    problem = "Waiting for new frame";
}

void sendGray() {
    server.sendHeader("Cache-Control", "no-store");
    if(server.hasArg("mode")) { long n=server.arg("mode").toInt(); if(n>=0 && n<=11)requestedMode=uint8_t(n); }
    if(server.hasArg("level")) { long n=server.arg("level").toInt(); if(n>=0 && n<=255)requestedLevel=uint8_t(n); }
    if(server.hasArg("color")) { long n=server.arg("color").toInt(); if(n>=0 && n<=9)requestedColor=uint8_t(n); }
    if(server.hasArg("dict")) { long n=server.arg("dict").toInt(); if(n>=0 && n<=2)requestedDictionary=uint8_t(n); }
    if(server.hasArg("percent")) { long n=server.arg("percent").toInt(); if(n>=1 && n<=100)requestedPercent=uint8_t(n); }
    if(server.hasArg("x1") && server.hasArg("y1") && server.hasArg("x2") && server.hasArg("y2")) {
        int x1=server.arg("x1").toInt(), y1=server.arg("y1").toInt(), x2=server.arg("x2").toInt(), y2=server.arg("y2").toInt();
        if(x1>=0 && y1>=0 && x1<x2 && y1<y2 && x2<=OUTPUT_WIDTH && y2<=OUTPUT_HEIGHT) {roiX1=x1;roiY1=y1;roiX2=x2;roiY2=y2;}
        else {server.send(400,"text/plain","Invalid ROI");return;}
    }
    if (!gray || !frameId || !camera.isConnected() || millis() - lastFrame > 3000) {
        server.send(503, "text/plain", problem);
        return;
    }
    server.sendHeader("X-Channels", String(outputChannels));
    server.sendHeader("X-Markers", markerJson);
    server.sendHeader("X-Color", colorInfo);
    server.sendHeader("X-ROI", roiInfo);
    server.sendHeader("X-Frame-Id", String(frameId));
    server.sendHeader("X-Algorithm-MS", String(cvUs/1000.0f,1));
    server.sendHeader("X-CV-Mode", String(currentMode));
    server.sendHeader("X-CV-OK", cvOK?"1":"0");
    server.sendHeader("X-Objects", String(objectCount)+(truncated?"+":""));
    server.sendHeader("X-Center", center?String(center.x,1)+","+String(center.y,1):String(""));
    server.sendHeader("X-Box", box.width?String(box.x)+","+String(box.y)+","+String(box.width)+","+String(box.height):String(""));
    server.sendHeader("X-USB-FPS", String(usbFPS, 1));
    server.sendHeader("X-CV-FPS", String(cvFPS, 1));
    server.sendHeader("X-Decode-MS", String(decodeUs / 1000.0f, 1));
    server.sendHeader("X-Resize-MS", String(resizeUs / 1000.0f, 1));
    server.sendHeader("X-Source-Size", String(sourceW) + " x " + String(sourceH));
    server.sendHeader("X-PSRAM-KB", String(ESP.getFreePsram() / 1024));
    server.sendHeader("X-Camera-FPS-Requested", String(CAMERA_FPS));
    server.sendHeader("X-Width", String(OUTPUT_WIDTH));
    server.sendHeader("X-Height", String(OUTPUT_HEIGHT));
    // Avoid sending the same frame to the same browser twice.
    if (server.hasArg("after") && server.arg("after") == String(frameId)) {
        server.send(204, "text/plain", "");
        return;
    }
    // Binary length is explicit: zeros in the image are ordinary pixels.
    server.send_P(200, "application/octet-stream",
                  reinterpret_cast<const char*>(gray), GRAY_BYTES*outputChannels);
}

void updateStats() {
    const uint32_t now = millis();
    const uint32_t elapsed = now - lastStats;
    if (elapsed < 1000) return;
    const uint32_t received = camera.receivedFrames();
    usbFPS = (received - previousReceived) * 1000.0f / elapsed;
    cvFPS = (frameId - previousProcessed) * 1000.0f / elapsed;
    previousReceived = received;
    previousProcessed = frameId;
    lastStats = now;
    Serial.printf("USB %.1f FPS | CV %.1f FPS | %lux%lu -> %dx%d | decode %.1f ms | resize %.1f ms | CV %.1f ms | PSRAM %lu KB\n",
                  usbFPS, cvFPS, (unsigned long)sourceW, (unsigned long)sourceH,
                  OUTPUT_WIDTH, OUTPUT_HEIGHT, decodeUs / 1000.0, resizeUs / 1000.0, cvUs / 1000.0,
                  (unsigned long)(ESP.getFreePsram() / 1024));
}

void setup() {
    Serial.begin(115200);
    gray = static_cast<uint8_t*>(heap_caps_malloc(GRAY_BYTES*3, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!gray) {
        problem = "No PSRAM for output buffer";
        Serial.println(problem);
    } else {
        cameraStarted = camera.begin(CAMERA_WIDTH, CAMERA_HEIGHT, CAMERA_FPS);
        if (!cameraStarted) {
            problem = camera.lastError();
            Serial.println(problem);
        }
    }
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(WIFI_SSID, WIFI_PASSWORD)) Serial.println("WiFi AP failed");
    Serial.print("Open http://");
    Serial.println(WiFi.softAPIP());
    server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", WEB_PAGE); });
    server.on("/gray", HTTP_GET, sendGray);
    server.begin();
    lastStats = millis();
}

void loop() {
    updateImage();
    updateStats();
    server.handleClient();
    delay(1);
}
