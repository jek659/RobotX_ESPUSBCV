import argparse
from pathlib import Path

import cv2
import numpy as np

# Initial threshold and area settings.
DEFAULT_THRESHOLD = 91
DEFAULT_MIN_AREA = 300
DEFAULT_MAX_AREA = 2500
AREA_LIMIT = 20000  # Increase for larger objects.

ORIGINAL = "1 - Select ROI"
MASK = "2 - Threshold and area"
DEBUG = "3 - RobotX debug"


def make_mask(gray, threshold):
    # OpenCV THRESH_BINARY_INV: pixel <= threshold -> white.
    # RobotX threshold(..., true): pixel < threshold -> white.
    return cv2.threshold(gray, threshold - 1, 255,
                         cv2.THRESH_BINARY_INV)[1]


def inspect_mask(mask, min_area, max_area):
    # RobotX findContours uses 8-connected components and pixel area.
    n, _, stats, centers = cv2.connectedComponentsWithStats(
        mask, connectivity=8)
    objects = []
    for i in range(1, n):
        x, y, bw, bh, area = map(int, stats[i])
        accepted = min_area <= area <= max_area
        objects.append((x, y, bw, bh, area, centers[i], accepted))
    return objects


def defines(roi, threshold, min_area, max_area):
    x, y, w, h = roi
    return (f"#define ROI_X {x}\n#define ROI_Y {y}\n"
            f"#define ROI_W {w}\n#define ROI_H {h}\n"
            f"#define THRESHOLD {threshold}\n"
            f"#define MIN_AREA {min_area}\n#define MAX_AREA {max_area}")


def debug_view(mask, objects, config, source_shape, valid):
    h, w = mask.shape
    # Scale only the preview, never the image used for area measurements.
    scale = min(560 / w, 420 / h, 3.0)
    vw, vh = max(1, round(w * scale)), max(1, round(h * scale))
    view = cv2.resize(mask, (vw, vh), interpolation=cv2.INTER_NEAREST)
    view = cv2.cvtColor(view, cv2.COLOR_GRAY2BGR)
    accepted = sum(o[-1] for o in objects)
    # Avoid unreadable labels on images with thousands of tiny components.
    ordered = sorted(objects, key=lambda o: (not o[-1], -o[4]))
    for x, y, bw, bh, area, center, ok in ordered[:80]:
        color = (60, 220, 60) if ok else (60, 80, 255)
        p1 = (int(x * scale), int(y * scale))
        p2 = (min(vw - 1, int((x + bw) * scale) - 1),
              min(vh - 1, int((y + bh) * scale) - 1))
        cv2.rectangle(view, p1, (max(p1[0], p2[0]), max(p1[1], p2[1])), color, 1)
        label = str(area)
        tw = cv2.getTextSize(label, cv2.FONT_HERSHEY_SIMPLEX, .45, 1)[0][0]
        lx = max(0, min(p1[0], vw - tw - 2))
        ly = max(11, min(vh - 2, p1[1] - 4 if p1[1] >= 16 else p1[1] + 13))
        cv2.putText(view, label, (lx, ly), cv2.FONT_HERSHEY_SIMPLEX, .45, (0, 0, 0), 3, cv2.LINE_AA)
        cv2.putText(view, label, (lx, ly), cv2.FONT_HERSHEY_SIMPLEX, .45, color, 1, cv2.LINE_AA)
        if ok:
            cv2.circle(view, (int(center[0] * scale), int(center[1] * scale)), 2, color, -1)

    panel = np.full((max(vh, 420), vw + 350, 3), 28, np.uint8)
    panel[:vh, :vw] = view
    tx = vw + 14

    def text(s, y, color=(230, 230, 230), size=.55):
        cv2.putText(panel, s, (tx, y), cv2.FONT_HERSHEY_SIMPLEX, size, color, 1, cv2.LINE_AA)

    text("ROBOTX CONFIG", 24, (110, 220, 255), .65)
    for i, line in enumerate(config.splitlines()):
        text(line, 52 + i * 23)
    sh, sw = source_shape
    text(f"Frame: {sw} x {sh}", 224)
    text(f"White objects: {len(objects)}", 248)
    text(f"Accepted: {accepted}", 272, (60, 220, 60), .65)
    text("Filter: pixel area only", 295)
    min_area = int(config.split("#define MIN_AREA ")[1].splitlines()[0])
    if not valid:
        text("MIN_AREA > MAX_AREA", 319, (60, 80, 255))
    elif sum(o[4] >= min_area for o in objects) > 32:
        text("Warning: ESP contour limit 32", 319, (60, 160, 255), .47)
    else:
        text("Green: accepted / Red: rejected", 319, (180, 180, 180), .47)
    text("Labels: white pixel area", 342, (180, 180, 180), .5)
    text("2 x RMB: select ROI", 364, size=.48)
    text("R: reset   S: save   ESC: exit", 392, size=.48)
    return panel


def main():
    parser = argparse.ArgumentParser(description="RobotX ROI / threshold / area tuner")
    parser.add_argument("image", nargs="?", default=str(Path(__file__).with_name("1.jpg")))
    parser.add_argument("--scale", type=int, choices=[1, 2, 4, 8], default=1)
    parser.add_argument("--area-limit", type=int, default=AREA_LIMIT)
    args = parser.parse_args()
    path = Path(args.image)
    try:
        image = cv2.imdecode(np.fromfile(path, dtype=np.uint8), cv2.IMREAD_COLOR)
    except (OSError, cv2.error):
        image = None
    if image is None:
        raise SystemExit(f"Cannot open image: {path}")
    if args.scale != 1:
        image = cv2.resize(image, (max(1, image.shape[1] // args.scale),
                                   max(1, image.shape[0] // args.scale)),
                           interpolation=cv2.INTER_AREA)
    gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
    H, W = gray.shape
    roi = (0, 0, W, H)
    start = None
    cursor = None
    area_limit = max(1, min(args.area_limit, W * H))

    def mouse(event, x, y, flags, param):
        nonlocal roi, start, cursor
        x, y = max(0, min(W - 1, x)), max(0, min(H - 1, y))
        if event == cv2.EVENT_RBUTTONDOWN:
            if start is None:
                start = cursor = (x, y)
            else:
                x0, y0 = start
                roi = (min(x0, x), min(y0, y),
                       abs(x - x0) + 1, abs(y - y0) + 1)
                start = cursor = None
        elif event == cv2.EVENT_MOUSEMOVE and start is not None:
            cursor = (x, y)

    cv2.namedWindow(ORIGINAL, cv2.WINDOW_AUTOSIZE)
    cv2.namedWindow(MASK, cv2.WINDOW_NORMAL)
    cv2.resizeWindow(MASK, 550, 480)
    cv2.namedWindow(DEBUG, cv2.WINDOW_AUTOSIZE)
    cv2.setMouseCallback(ORIGINAL, mouse)
    noop = lambda _: None
    cv2.createTrackbar("Threshold", MASK, DEFAULT_THRESHOLD, 255, noop)
    cv2.createTrackbar("Min area", MASK, min(DEFAULT_MIN_AREA, area_limit), area_limit, noop)
    cv2.createTrackbar("Max area", MASK, min(DEFAULT_MAX_AREA, area_limit), area_limit, noop)
    last = None
    last_preview = None
    config = ""
    valid = False
    print("Two right clicks select ROI. R resets. S saves defines. ESC exits.")
    try:
        while True:
            threshold = cv2.getTrackbarPos("Threshold", MASK)
            min_area = max(1, cv2.getTrackbarPos("Min area", MASK))
            max_area = cv2.getTrackbarPos("Max area", MASK)
            preview = (roi, start, cursor)
            if preview != last_preview:
                x, y, w, h = roi
                original = image.copy()
                cv2.rectangle(original, (x, y), (x+w-1, y+h-1), (0, 255, 0), 2)
                if start is not None and cursor is not None:
                    cv2.rectangle(original, start, cursor, (0, 255, 255), 1)
                    cv2.circle(original, start, 3, (0, 255, 255), -1)
                cv2.imshow(ORIGINAL, original)
                last_preview = preview

            state = (roi, threshold, min_area, max_area)
            if state != last:
                x, y, w, h = roi
                mask = make_mask(gray[y:y+h, x:x+w], threshold)
                valid = min_area <= max_area
                objects = inspect_mask(mask, min_area, max_area)
                config = defines(roi, threshold, min_area, max_area)
                cv2.imshow(MASK, mask)
                cv2.imshow(DEBUG, debug_view(mask, objects, config, gray.shape, valid))
                last = state
            key = cv2.waitKey(20) & 0xFF
            if key == 27:
                break
            if key in (ord('r'), ord('R')):
                start = cursor = None
                roi = (0, 0, W, H)
            if key in (ord('s'), ord('S')):
                if not valid:
                    print("Invalid area range: MIN_AREA must be <= MAX_AREA")
                else:
                    destination = path.resolve().with_name("robotx_config.h")
                    destination.write_text(config + "\n", encoding="utf-8")
                    print("\n" + config + f"\nSaved: {destination}\n")
            if any(cv2.getWindowProperty(name, cv2.WND_PROP_VISIBLE) < 1
                   for name in (ORIGINAL, MASK, DEBUG)):
                break
    finally:
        cv2.destroyAllWindows()
        if valid:
            print("\n" + config)
        else:
            print("Invalid area range; adjust MIN_AREA and MAX_AREA.")


if __name__ == "__main__":
    main()
