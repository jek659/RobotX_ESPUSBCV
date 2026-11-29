#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>
USBCamera camera;
VisionDecoder vision;
RobotX_CV2 cv;
#include <esp_heap_caps.h>
static uint8_t* gray = nullptr;
void setup() {
  Serial.begin(115200);
  gray = (uint8_t*)heap_caps_malloc(320*240, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!gray) { Serial.println("No PSRAM for gray image"); return; }
  camera.begin(640,480,15);
}
void loop() {
  if (!gray) { delay(1000); return; }
  CameraFrame photo = camera.getFrame();
  if (!photo) return;
  VisionImage rgb = vision.decode(photo, VisionFormat::RGB888, VisionScale::HALF);
  if (!rgb || rgb.width!=320 || rgb.height!=240) return;
  auto color = cv.detectColor(rgb,80,60,240,180,CVColor::RED,60);
  for (unsigned y=0; y<rgb.height; ++y) {
    const uint8_t* p = rgb.row(y);
    for (unsigned x=0; x<rgb.width; ++x,p+=3)
      gray[y*320+x] = (77*p[0]+150*p[1]+29*p[2]+128)>>8;
  }
  auto markers = cv.detectAruco(CVImage(gray,320,240,320,320*240));
  Serial.printf("red %.1f%%, found %d; markers %u\n",color.percent,color.found,unsigned(markers.count));
  delay(200);
}
