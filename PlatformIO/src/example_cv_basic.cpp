#include <Arduino.h>
#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>

USBCamera camera;
VisionDecoder vision;
RobotX_CV2 cv;
bool cameraOK = false;

void setup() {
    Serial.begin(115200);
    cameraOK = camera.begin(640, 480, 15);
    if (!cameraOK) Serial.println(camera.lastError());
}

void loop() {
    if (!cameraOK) { delay(1000); return; }
    static uint32_t last = 0;
    if (millis() - last < 200 || !camera.available()) { delay(1); return; }
    last = millis();

    CameraFrame photo = camera.getFrame(0);
    if (!photo) return;

    VisionImage image = vision.decode(photo, VisionFormat::GRAY8, VisionScale::HALF);
    if (!image) { Serial.println(vision.lastError()); return; }

    cv.threshold(image, 100);
    CVCenter center = cv.findCenter(image);

    Serial.printf("%lux%lu | decode %.1f ms", (unsigned long)image.width,
                  (unsigned long)image.height, vision.decodeTimeUs()/1000.0);
    if (center) Serial.printf(" | x=%.1f y=%.1f area=%lu", center.x, center.y,
                             (unsigned long)center.area);
    Serial.println();
}
