#include <Arduino.h>
#include <RobotX_CV2.h>

RobotX_CV2 cv;
uint8_t pixels[25] = {
  0,0,0,0,0,
  0,200,200,200,0,
  0,200,200,200,0,
  0,200,200,200,0,
  0,0,0,0,0
};
void setup() {
  Serial.begin(115200);
  delay(1000);
  CVImage image(pixels, 5, 5, 5, sizeof(pixels));
  cv.threshold(image, 128);
  CVCenter center = cv.findCenter(image);
  if (center) Serial.printf("Center: %.1f %.1f, area: %lu\n", center.x, center.y, (unsigned long)center.area);
  CVContours objects = cv.findContours(image, 2);
  if (objects) Serial.printf("Objects: %lu\n", (unsigned long)objects.count);
  else Serial.println(cv.lastError());
}
void loop() {}
