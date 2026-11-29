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
  VisionImage image = vision.decode(photo, VisionFormat::GRAY8, VisionScale::HALF);
  if (!image) return;
  uint32_t t = micros();
  CVArucoResult markers = cv.detectAruco(image);
  if (!markers.ok) { Serial.println(cv.lastError()); delay(200); return; }
  Serial.printf("Markers: %u | detect: %.1f ms | truncated: %d\n", unsigned(markers.count), (micros()-t)/1000.0, markers.truncated);
  for (int i=0; i<markers.count; ++i) {
    const CVArucoMarker& m = markers[i];
    Serial.printf("ID %d center: %.1f %.1f\n", m.id, m.center.x, m.center.y);
    for (int j=0; j<4; ++j)
      Serial.printf("Corner %d: %.1f %.1f\n", j, m.corners[j].x, m.corners[j].y);
  }
  delay(200);
}
