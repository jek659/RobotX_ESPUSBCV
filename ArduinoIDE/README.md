# RobotX CV для Arduino IDE

Эта папка предназначена для тех, кто хочет работать с проектом через **Arduino IDE 2.x**.

---

## 1. Что вы получите

Внутри уже лежат:

- скетчи для проверки библиотек
- библиотеки RobotX
- примеры ArUco, цвета и веб-демо

Главная идея такая:

1. Получить JPEG с камеры
2. Декодировать его
3. Применить алгоритм CV
4. Получить результат в Serial Monitor или в веб-интерфейсе

---

## 2. Обязательные сторонние библиотеки

Кроме библиотек RobotX, нужны две внешние библиотеки:

1. **ESP32_USB_Stream** — библиотека работы с USB UVC камерой  
   Автор / источник: Espressif / `esp-arduino-libs`

2. **JPEGDEC** — библиотека декодирования JPEG  
   Автор / источник: Larry Bank (`bitbank2`)

Подробности и авторство:

- [THIRD_PARTY.md](THIRD_PARTY.md)
- [../THIRD_PARTY.md](../THIRD_PARTY.md)

---

## 3. Как установить

### Шаг 1. Установить Arduino core

В Arduino IDE откройте **Boards Manager** и установите:

- **esp32 by Espressif Systems**
- **версия 2.0.6**

> Для этого проекта подтверждена работа именно на **2.0.6**.

### Шаг 2. Установить библиотеки

Откройте путь к папке `Sketchbook` в Arduino IDE.

Обычно это:

```text
Documents/Arduino/
```

В папку:

```text
Documents/Arduino/libraries/
```

скопируйте:

- `RobotX_USBCamera`
- `RobotX_Vision`
- `RobotX_CV2`
- `ESP32_USB_Stream`
- `JPEGDEC`

После этого перезапустите Arduino IDE.

---

## 4. Настройки платы

Выберите:

- **Board:** `ESP32S3 Dev Module`

Используйте такие настройки.

![Настройки Arduino IDE для ESP32-S3 и ядра 2.0.6](../docs/arduino_ide_esp32s3_2_0_6_settings.png)

### Проверенная конфигурация

| Параметр | Значение |
|---|---|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Disabled |
| CPU Frequency | 240MHz (WiFi) |
| Core Debug Level | None или Info |
| USB DFU On Boot | Disabled |
| Erase All Flash Before Sketch Upload | Disabled |
| Events Run On | Core 1 |
| Flash Mode | QIO 80MHz |
| Flash Size | 16MB (128Mb) |
| JTAG Adapter | Integrated USB JTAG или Disabled |
| Arduino Runs On | Core 1 |
| USB Firmware MSC On Boot | Disabled |
| Partition Scheme | 8M with spiffs (3MB APP/1.5MB SPIFFS) |
| PSRAM | OPI PSRAM |
| Upload Mode | UART0 / Hardware CDC |
| Upload Speed | 921600 или 460800 |
| USB Mode | USB-OTG (TinyUSB) |

> Камера подключается в **OTG**, а загрузка и Serial Monitor — через UART/USB самой платы.

---

## 5. Какие скетчи запускать

### 1. `RobotX_CV_Basic`

Самая простая проверка:

- получение кадра
- декодирование
- бинаризация
- поиск центра объекта

### 2. `RobotX_Aruco`

Проверка ArUco:

- ID
- центр
- 4 угла

### 3. `RobotX_ColorROI`

Проверка цвета в зоне интереса:

- YES / NO
- процент заполнения

### 4. `RobotX_Combined`

Комбинированный пример.

### 5. `RobotX_GrayWeb`

Веб-демо с обработкой изображения.

---

## 6. Рекомендуемый порядок проверки

### Шаг 1
Откройте `RobotX_CV_Basic`.

Если всё работает, значит:

- камера определяется
- JPEG приходит
- декодирование работает
- базовые функции CV работают

### Шаг 2
Откройте `RobotX_Aruco`.

### Шаг 3
Откройте `RobotX_ColorROI`.

### Шаг 4
Откройте `RobotX_GrayWeb`.

---

## 7. Что увидит пользователь

### В базовом примере

В Serial Monitor выводятся координаты центра объекта.

### В ArUco-примере

В Serial Monitor выводятся:

- ID
- центр
- 4 угла маркера

### В ColorROI-примере

В Serial Monitor выводятся:

- YES / NO
- процент заполнения выбранным цветом

### В GrayWeb

Появляется точка доступа Wi-Fi и страница с веб-интерфейсом.

---

## 8. Полезная заметка

Если проект не компилируется или падает на старте, первое, что нужно проверить:

- установлена ли версия **2.0.6**
- выбрана ли плата **ESP32S3 Dev Module**
- включена ли **OPI PSRAM**
- выбран ли **USB-OTG (TinyUSB)**

---

## 9. Итог

Arduino IDE версия проекта предназначена для максимально простого старта и особенно хорошо подходит:

- для учеников
- для уроков
- для демонстрации в видео
- для первых экспериментов с компьютерным зрением

