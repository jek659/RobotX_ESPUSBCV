# PC only. pip install opencv-contrib-python
import cv2
from pathlib import Path
p=Path('markers');p.mkdir(exist_ok=True)
d=cv2.aruco.getPredefinedDictionary(cv2.aruco.DICT_4X4_50)
for i in range(50):
    m=cv2.aruco.generateImageMarker(d,i,360)
    m=cv2.copyMakeBorder(m,60,60,60,60,cv2.BORDER_CONSTANT,value=255)
    cv2.imwrite(str(p/f'4x4_50_id_{i:02}.png'),m)
