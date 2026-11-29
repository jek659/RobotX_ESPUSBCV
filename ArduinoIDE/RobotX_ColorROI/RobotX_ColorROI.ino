#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>
USBCamera camera;
VisionDecoder vision;
RobotX_CV2 cv;
void setup() {
  Serial.begin(115200);
  camera.begin(640, 480, 15);
}
void loop() {
  CameraFrame photo = camera.getFrame();
  if (!photo) return;
  VisionImage image = vision.decode(photo, VisionFormat::RGB888, VisionScale::HALF);
  if (!image) return;
  CVColorResult color = cv.detectColor(image, 80, 60, 240, 180, CVColor::RED, 60);
  if (!color.ok) { Serial.println(cv.lastError()); delay(200); return; }
  Serial.printf("Red: %.1f%% | %s\n", color.percent, color.found ? "YES" : "NO");
  delay(200);
}
