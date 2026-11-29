# RobotX_Vision v0.2

Декодер JPEG для ESP32-S3 с PSRAM, Arduino / PlatformIO. Использует JPEGDEC (Larry Bank), ориентир для совместимости — тег 1.7.0: https://github.com/bitbank2/JPEGDEC/tree/1.7.0 . JPEGDEC загружается отдельно (Apache-2.0). RobotX_Vision не зависит от камеры, Wi-Fi или веб-сервера.

## Установка

Скопировать каталог RobotX_Vision в `lib/` проекта PlatformIO. JPEGDEC должен находиться в соседней папке `lib/JPEGDEC-master` (или `lib/JPEGDEC`). Используйте уже установленную рабочую копию. Нет `lib_deps` или Git-зависимостей в манифесте RobotX_Vision. Требуется включённая PSRAM.

## Использование

```cpp
#include <RobotX_Vision.h>
VisionDecoder vision; // глобально: рабочая память JPEGDEC не должна лежать на маленьком стеке loop()
// photo = camera.getFrame();
// if (photo) {
//     VisionImage image = vision.decode(photo);
//     if (image) Serial.println(image.at(10, 20));
// }
```

`decode(photo, format)` принимает любой объект с полями `data` и `size`, например CameraFrame. Можно передать JPEG из другого источника через `decode(jpegPointer, jpegSize, format)`.

Форматы:
- `VisionFormat::GRAY8` (по умолчанию): 1 байт на пиксель, 0..255; извлекает яркость JPEG без промежуточного RGB.
- `VisionFormat::RGB888`: R,G,B, по 8 бит на канал, 3 байта на пиксель.
- `VisionFormat::BGR888`: B,G,R, аналог порядка каналов OpenCV, 3 байта на пиксель.

`image.data` — изменяемый указатель на RAW-буфер, `image.width`, `image.height`, `image.channels`, `image.stride` (байт на строку), `image.size` (байт всего), `image.format`. Пиксели расположены по строкам, без padding. Начало координат — верхний левый угол. `image.at(x,y,channel=0)` читает канал; вне границ возвращает 0. `image.row(y)` даёт указатель на строку или nullptr. `if (image)` проверяет успех. `vision.lastError()` и `vision.jpegError()` — диагностика; `vision.decodeTimeUs()` — время завершённой попытки декодирования, включая подготовку; `vision.bufferCapacity()` — выделенная PSRAM; `vision.release()` освобождает её.

```cpp
VisionImage image = vision.decode(photo, VisionFormat::RGB888);
if (image) {
    uint8_t r = image.at(10,20,0);
    uint8_t g = image.at(10,20,1);
    uint8_t b = image.at(10,20,2);
}
```

Буфер принадлежит VisionDecoder. Не вызывать free(image.data). Он действителен до следующего вызова decode (даже неудачного), release или уничтожения объекта. Копия VisionImage не копирует пиксели. Для хранения двух изображений нужны два независимых декодера или собственная копия буфера. Вызывайте из одной задачи; не вызывайте camera.getFrame() из другой задачи во время декодирования того же фото. JPEG-буфер камеры не изменяется. Размер изображения берётся из заголовка JPEG.

Память для 640×480: GRAY8 307200 байт, RGB/BGR 921600 байт. Буфер переиспользуется и растёт по необходимости; переключение на меньший формат не освобождает резерв автоматически. JPEGDEC декодирует блоками, поэтому полноразмерный RGBA-буфер не выделяется. Нет отдельного resize, threshold, Wi-Fi, OpenCV или нейросетей; это отдельный слой декодирования. Поддержка JPEG ограничена возможностями JPEGDEC (baseline; progressive не поддерживается). Размеры до 4096×4096 с учётом доступной PSRAM; на 8 МБ практически значительно меньше.

Проверка на плате и реальная сборка PlatformIO ещё не выполнены. На ПК протестирована логика обёртки с имитацией выходных блоков декодера, а не реальное декодирование JPEG.

## Новое в v0.2 — масштаб при декодировании

```cpp
VisionImage image = vision.decode(photo, VisionFormat::GRAY8, VisionScale::HALF);
```

FULL (1:1, по умолчанию), HALF (1/2), QUARTER (1/4), EIGHTH (1/8).
Для JPEG 640×480 выход соответственно 640×480, 320×240, 160×120, 80×60.
Масштаб передаётся JPEGDEC напрямую; отдельный полноразмерный выходной буфер не создаётся.
При нечётных размерах результат округляется вверх. `image.width`, `height`, `stride` и `size` описывают уменьшенное изображение.
Предыдущие вызовы без масштаба остаются совместимыми. Цветовые форматы тоже принимают параметр масштаба, но не проверены на реальной камере.
При переходе с FULL на HALF в работающем процессе можно вызвать `vision.release()` до нового decode, чтобы освободить старый резерв.
Масштаб не меняет разрешение, FPS или нагрев USB-камеры напрямую.
