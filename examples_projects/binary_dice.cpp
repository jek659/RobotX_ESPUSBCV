#include <Arduino.h>
#include <WiFi.h>

#include <RobotX_USBCamera.h>
#include <RobotX_Vision.h>
#include <RobotX_CV2.h>

#define SNAPSHOT_CAPACITY (512 * 1024)
#include <RobotX_Snapshot.h>

// ========== CONFIG ==========

#define WIFI_SSID ""
#define WIFI_PASS ""

#define IMAGE_SCALE VisionScale::HALF

// Настройки из Python
#define ROI_X 0
#define ROI_Y 0
#define ROI_W 640
#define ROI_H 480

#define THRESHOLD 59
#define MIN_AREA 305
#define MAX_AREA 2500

#define DEBUG_MODE 2

// ============================

USBCamera camera;
VisionDecoder vision;
RobotX_CV2 cv;

bool serverStarted = false;
bool serverAttempted = false;
bool cameraOK = false;

// Коэффициент масштабирования
const int SCALE = (int)IMAGE_SCALE;

// Пересчет координат ROI
const int X = ROI_X / SCALE;
const int Y = ROI_Y / SCALE;

const int W = (ROI_X + ROI_W + SCALE - 1) / SCALE - X;
const int H = (ROI_Y + ROI_H + SCALE - 1) / SCALE - Y;

// Пересчет площадей
const int AREA_SCALE = SCALE * SCALE;

const int MIN_A = max(1, MIN_AREA / AREA_SCALE);
const int MAX_A = MAX_AREA / AREA_SCALE;

void setup() {
    Serial.begin(115200);
    delay(1000);

    cameraOK = camera.begin(640, 480, 15);
    delay(500);

    if (!cameraOK) {
        Serial.println(camera.lastError());
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    delay(500);

    // Вывод пересчитанных параметров
    Serial.println("===== RobotX CONFIG =====");

    Serial.printf("Scale: %d\n", SCALE);
    Serial.printf("ROI_X: %d\n", X);
    Serial.printf("ROI_Y: %d\n", Y);
    Serial.printf("ROI_W: %d\n", W);
    Serial.printf("ROI_H: %d\n", H);
    Serial.printf("MIN_AREA: %d\n", MIN_A);
    Serial.printf("MAX_AREA: %d\n", MAX_A);

    Serial.println("=========================");
}

void loop() {

    if (!cameraOK) {
        delay(1000);
        return;
    }

    // Запуск Snapshot
    if (!serverAttempted && WiFi.status() == WL_CONNECTED) {

        serverAttempted = true;
        serverStarted = snapshotBegin();

        if (serverStarted) {
            Serial.print("http://");
            Serial.print(WiFi.localIP());
            Serial.println("/get_snapshot");
        } else {
            Serial.println("SNAPSHOT ERROR");
        }
    }

    // Получение фотографии
    CameraFrame photo = camera.getFrame();

    if (!photo) {
        Serial.println("CAMERA ERROR");
        delay(200);
        return;
    }

    // DEBUG 0: оригинальный JPEG
    if (DEBUG_MODE == 0) {
        snapshotUpdate(photo);
    }

    // Декодирование с выбранным масштабом
    VisionImage image = vision.decode(
        photo,
        VisionFormat::GRAY8,
        IMAGE_SCALE
    );

    if (!image) {
        Serial.println("DECODE ERROR");
        delay(200);
        return;
    }

    // DEBUG 1: серое изображение
    if (DEBUG_MODE == 1) {
        snapshotUpdate(image);
    }

    // Выделение автоматически пересчитанной ROI
    CVImage roi = cv.crop(image, X, Y, W, H);

    if (!roi) {
        Serial.println("ROI ERROR");
        Serial.printf("Frame: %d x %d\n",
                      image.width, image.height);
        delay(200);
        return;
    }

    // Обратная бинаризация
    cv.threshold(roi, THRESHOLD, true);

    // DEBUG 2: бинарная маска
    if (DEBUG_MODE == 2) {
        snapshotUpdate(roi);
    }

    // Поиск контуров
    CVContours contours = cv.findContours(roi, MIN_A);

    if (!contours.ok || contours.truncated) {
        Serial.println("CONTOURS ERROR");
        delay(200);
        return;
    }

    int dice = 0;

    // Фильтрация по площади
    for (int i = 0; i < contours.count; i++) {

        CVContour c = contours[i];

        if (c.center.area > MAX_A) continue;

        dice++;
    }

    // Вывод результата
    if (dice >= 1 && dice <= 6) {
        Serial.printf("DICE: %d\n", dice);
    } else {
        Serial.println("DICE: NOT FOUND");
    }

    delay(200);
}