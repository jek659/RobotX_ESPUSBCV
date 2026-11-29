# RobotX_CV2 0.1.0

Мини-библиотека компьютерного зрения для ESP32-S3 с PSRAM. Не принимает JPEG и не использует OpenCV: на входе готовый GRAY8. Работает с RobotX_Vision v0.2, но не зависит от неё при сборке. Внешних зависимостей нет.

## Установка

Папку RobotX_CV2 целиком положить в lib/ проекта PlatformIO. Для Arduino IDE доступен library.properties. Для ESP32 требуется включённая PSRAM для операций с рабочими буферами. Не изменять проверенный platformio.ini или библиотеки USB/декодирования. Пример Basic работает без камеры.

```cpp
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
    if (!cv.threshold(image, 100, true)) return; // чёрные объекты становятся белыми
    CVCenter center = cv.findCenter(image);
    if (center) Serial.printf("X: %.1f Y: %.1f\n", center.x, center.y);
    delay(200);
}
```

## Методы

| Метод | Назначение |
|---|---|
| `threshold(image, level=128, inverse=false)` | >= level -> 255, иначе 0. inverse=true меняет местами белое и чёрное |
| `invert(image)` | 255 - значение пикселя |
| `crop(image, x, y, width, height)` | Возвращает представление прямоугольной области без копирования. Координаты от левого верхнего угла, за пределами изображения ошибка |
| `blur(image, radius=1)` | Среднее по квадратному окну (2r+1)x(2r+1), округление, повтор границ |
| `erode(image, radius=1)` | Минимум по квадратному окну, белый объект уменьшается |
| `dilate(image, radius=1)` | Максимум по квадратному окну, белый объект увеличивается |
| `sobel(image)` | Градиент 3x3, abs(Gx)+abs(Gy), насыщение 255, граница 0 |
| `findCenter(image, level=128)` | Центр всех пикселей >= level, площадь в пикселях |
| `findContours(image, minArea=1, level=128, connectivity=8, maxContours=32)` | Связные компоненты, ограничивающие прямоугольники, центры, площади, граничные пиксели |
| `lastError()` | Ошибка последней операции (пустая строка, если ошибки нет) |
| `release()` | Освободить внутренние рабочие буферы |

Радиус от 0 до 8, 0 — без изменения. Все фильтры и бинаризация изменяют входной массив. Для сохранения исходника сделайте копию. Они возвращают bool. `crop`, `findCenter` и `findContours` не изменяют исходник. `CVCenter.found` означает наличие объекта; пустой результат не обязательно ошибка. `CVContours.ok` означает успешный поиск, даже если count=0.

## Область и контуры

```cpp
CVImage roi = cv.crop(image, 80, 60, 160, 120);
if (roi) cv.threshold(roi, 100);
```

ROI — вид на исходное изображение, сохраняет stride (длина строки исходника). Изменения видны в исходнике; координаты при поиске объекта локальные. Для передачи ROI как плотного массива копируйте каждую строку отдельно (`roi.row(y)`, `roi.width` байт). Указатель действителен до следующего декодирования/освобождения исходника.

```cpp
CVContours objects = cv.findContours(image, 30);
if (objects) {
    for (uint32_t i=0; i<objects.count; ++i) {
        const CVContour& c = objects[i];
        Serial.printf("area=%lu, x=%.1f, y=%.1f\n", (unsigned long)c.center.area, c.center.x, c.center.y);
        // c.box.x, c.box.y, c.box.width, c.box.height
        // objects.points[c.pointOffset + j], j < c.pointCount
    }
}
```

`findContours` — не точный аналог OpenCV: возвращает связные компоненты белого переднего плана, а границы — неупорядоченный список граничных пикселей (включая границы отверстий), без полигонов, иерархии и вычисления длины периметра. Компоненты в порядке обнаружения сверху вниз/слева направо, не по площади. `truncated=true` означает, что подходящих компонентов больше лимита. Для получения центров отдельных объектов используйте `c.center`. Результат принадлежит cv и действителен до следующего findContours(), release() или уничтожения cv.

## Память и производительность

При 320x240: изображение 75 КиБ, blur требует 150 КиБ рабочего буфера, морфология/Sobel — 75 КиБ, поиск контуров — примерно 610 КиБ плюс метаданные (очередь, битовая карта, граничные точки). Буферы выделяются в PSRAM при первом использовании, сохраняются для следующих кадров и растут по мере необходимости. При использовании всех методов — примерно 760 КиБ плюс метаданные; входное изображение не входит в эту оценку. `cv.release()` освобождает буферы. Никакой дополнительной памяти для threshold/invert/findCenter. При ошибке памяти возвращается неуспех, SRAM не используется как запасной вариант на ESP32.

Один экземпляр на одну задачу. Не вызывать параллельно из разных потоков. Не передавать RGB888/BGR888. CVImage поддерживает неплотные строки и валидирует размер. Максимальные размеры 65535 на ось, реальные ограничения по памяти значительно ниже.

Тесты на ПК: `g++ -std=c++11 -Isrc src/RobotX_CV2.cpp tests/test.cpp -o cvtest && ./cvtest`. Проверена логика C++ на 200 группах тестов, в том числе сравнение фильтров с простым эталоном. Сборка PlatformIO и скорость на реальной ESP32 не проверены.

## v0.2 — ArUco и цвет

Скопируйте папку RobotX_CV2 в `lib` (PlatformIO) или `Arduino/libraries` (Arduino IDE) с заменой старой версии. Не требуется Git или новые библиотеки. Прежние методы остались без изменения. Примеры Aruco, ColorROI, Combined работают с RobotX_USBCamera и RobotX_Vision v0.2. Выход камеры 640×480/15 FPS, декодирование HALF 320×240. Время выполнения необходимо измерить на ESP32.

### ArUco

```cpp
VisionImage image = vision.decode(photo, VisionFormat::GRAY8, VisionScale::HALF);
CVArucoResult markers = cv.detectAruco(image);
if (markers.ok) {
  for (int i=0; i<markers.count; ++i) {
    auto marker = markers[i];
    Serial.println(marker.id);
    Serial.println(marker.center.x);
    Serial.println(marker.center.y);
  }
}
```

`detectAruco(image, dictionary, minSide, maxBitErrors, maxMarkers)` defaults: DICT_4X4_50, 24 pixels, 0 bit errors, 16 markers. Select `CVArucoDictionary::DICT_5X5_50` or `DICT_6X6_50` if using those printouts. IDs 0–49. maxBitErrors 0 or 1; exact matching recommended. Use one-cell black border and light quiet zone around the marker. Corners in canonical marker order (TL, TR, BR, BL), not sorted by screen positions after rotation. Center = projective center (intersection of diagonals). All coordinates in pixels of the input image; scale to original camera coordinates if needed. `ok` means detection completed, `count=0` means nothing found, `truncated` means a candidate/result limit was reached. `operator bool` means at least one found. Result storage valid until next detectAruco or release; prior findContours results are invalidated. No modification of source pixels. No camera pose, calibration, lens correction or hierarchy. Uses Otsu global threshold, black connected components, convex hull, quad fitting, perspective sampling, dictionary and rotation matching. Uneven lighting, motion blur, occlusion, tiny markers and missing white margins may cause missed/false detections. Try markers 40–80+ pixels wide at 320×240; actual minimum depends on lighting and dictionary. Max 256 candidate components. Workspace is PSRAM: existing contour buffers ~610 KiB at 320×240, mask 75 KiB, plus hull and result metadata (hull grows with boundary size). No OpenCV on ESP32. Dictionary tables generated from OpenCV 4.13's marker renderer; official docs: https://docs.opencv.org/4.x/d5/dae/tutorial_aruco_detection.html .

### Color

```cpp
VisionImage image = vision.decode(photo, VisionFormat::RGB888, VisionScale::HALF);
auto r = cv.detectColor(image, 80, 60, 240, 180, CVColor::RED, 60);
if (r.ok && r.found) { /* red occupies at least 60% */ }
```

ROI coordinates are half-open: x1,y1 included; x2,y2 excluded. (0,0,320,240) is the entire 320×240 frame. Coordinates outside frame or empty ROI are rejected (`ok=false`). Default threshold is 50%; pass 60 or higher for strict majority. `percent` is matching pixels / all ROI pixels × 100, not probability. `matched` and `total` are counts. `found` indicates threshold reached. `operator bool` = ok && found. Color presets RED, ORANGE, YELLOW, GREEN, CYAN, BLUE, MAGENTA, WHITE, BLACK, GRAY. RGB888 and BGR888 supported, GRAY8 rejected. No image modification, no image-sized allocation. HSV thresholds are heuristic; lighting/white balance may require tuning. Custom range: `CVHSVRange{345,15,80,255,55,255}` = red, hue wrap, saturation/value in 0..255; hue in degrees 0..359. `cv.detectColor(image,x1,y1,x2,y2,range,60)`. One decoder output buffer is reused; if both color and ArUco are needed, use RGB once and convert to GRAY8 in separate buffer (Combined example). No data race: one CV instance per task.

### PC tests

`g++ -std=c++11 -O2 -I src src/*.cpp tests/test.cpp -o test && ./test`

`g++ -std=c++11 -O2 -I src src/*.cpp tests/test_color.cpp -o test_color && ./test_color`

`python tests/test_detection.py` (requires Python OpenCV 4.13 and NumPy only on PC; checks against OpenCV marker generation). 200 legacy test groups, 61 color test groups, 720 single-marker cases (600 rotations of all IDs + 120 perspective cases), 3 multi-marker and 6 negative cases. Max tested perspective corner coordinate error ~0.97 px. These are synthetic tests, not a guarantee of real-camera accuracy. Arduino/PlatformIO build and ESP32 hardware tests not performed.
