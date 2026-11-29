# PC-only interoperability test; firmware has no OpenCV dependency.
import cv2, numpy as np, pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
rng=np.random.default_rng(4)
with tempfile.TemporaryDirectory() as td:
 exe=pathlib.Path(td)/'runner'; raw=pathlib.Path(td)/'frame.raw'
 subprocess.run(['g++','-std=c++11','-O2','-I',str(root/'src'),*map(str,(root/'src').glob('*.cpp')),str(root/'tests/aruco_runner.cpp'),'-o',str(exe)],check=True)
 def run(img,d):
  img.tofile(raw)
  return [list(map(float,l.split())) for l in subprocess.check_output([str(exe),str(raw),str(d)],text=True).splitlines()]
 total=0;fail=[];errs=[]
 for di,n in enumerate((4,5,6)):
  dictionary=cv2.aruco.getPredefinedDictionary(getattr(cv2.aruco,f'DICT_{n}X{n}_50'))
  for i in range(50):
   marker=cv2.aruco.generateImageMarker(dictionary,i,112)
   for r in range(4):
    marker_r=np.rot90(marker,-r).copy()
    img=np.full((240,320),235,np.uint8);img[60:172,100:212]=marker_r
    got=run(img,di)
    q=np.array([[100,60],[211,60],[211,171],[100,171]])
    expected=np.roll(q,-r,axis=0)
    if len(got)!=1 or got[0][0]!=i or np.max(abs(np.array(got[0][3:]).reshape(4,2)-expected))>1:fail.append((di,i,r,got))
    total+=1
  for i in (0,5,17,31,49):
   marker=cv2.aruco.generateImageMarker(dictionary,i,112)
   for j in range(8):
    q=np.array([[91,49],[226,66],[203,196],[75,165]],np.float32)+rng.uniform(-16,16,(4,2)).astype(np.float32)
    r=j%4; q=np.roll(q,-r,axis=0).copy()
    H=cv2.getPerspectiveTransform(np.array([[0,0],[111,0],[111,111],[0,111]],np.float32),q)
    img=cv2.warpPerspective(marker,H,(320,240),borderValue=235)
    img=cv2.GaussianBlur(img,(3,3),.6)
    got=run(img,di);total+=1
    if len(got)!=1 or got[0][0]!=i:fail.append((di,i,j,got));continue
    err=np.max(abs(np.array(got[0][3:]).reshape(4,2)-q));errs.append(err)
    if err>6:fail.append((di,i,j,err))
  img=np.full((240,320),255,np.uint8)
  img[20:100,20:100]=cv2.aruco.generateImageMarker(dictionary,1,80)
  img[125:215,170:260]=cv2.aruco.generateImageMarker(dictionary,27,90)
  assert sorted(int(v[0]) for v in run(img,di))==[1,27]
  assert not run(np.zeros((240,320),np.uint8),di)
  img=np.full((240,320),255,np.uint8);img[40:160,60:180]=0;assert not run(img,di)
 print(f'{total} single-marker cases, {len(fail)} failures, max perspective corner error {max(errs):.2f}px; 3 multi-marker and 6 negative cases')
 if fail: print(fail[:15]);raise SystemExit(1)
