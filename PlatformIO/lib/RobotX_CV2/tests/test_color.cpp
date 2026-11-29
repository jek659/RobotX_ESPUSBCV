#include "RobotX_CV2.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
int main(){RobotX_CV2 cv;int count=0;
 enum class F { GRAY8, RGB888, BGR888 }; struct Image {uint8_t* data;unsigned width,height;size_t stride,size;uint8_t channels; F format;};
 const uint8_t colors[][3]={{255,0,0},{255,128,0},{255,255,0},{0,255,0},{0,255,255},{0,0,255},{255,0,255},{255,255,255},{0,0,0},{128,128,128}};
 for(int k=0;k<10;k++)for(int bgr=0;bgr<2;bgr++){
  std::vector<uint8_t> pixels(4*16,0xAA);for(int y=0;y<4;y++)for(int x=0;x<4;x++){auto p=pixels.data()+16*y+3*x;p[0]=colors[k][bgr?2:0];p[1]=colors[k][1];p[2]=colors[k][bgr?0:2];}
  Image im{pixels.data(),4,4,16,pixels.size(),3,bgr?F::BGR888:F::RGB888};auto original=pixels;
  auto res=cv.detectColor(im,1,1,4,4,CVColor(k),100);assert(res&&res.ok&&res.total==9&&res.matched==9&&res.percent==100);assert(original==pixels);++count;
  res=cv.detectColor(im,1,1,4,4,CVColor((k+1)%10),50);assert(res.ok&&!res&&res.matched==0);++count;
  assert(!cv.detectColor(im,-1,0,4,4,CVColor(k)).ok);assert(!cv.detectColor(im,0,0,5,4,CVColor(k)).ok);assert(!cv.detectColor(im,0,0,4,4,CVColor(k),101).ok);im.channels=1;assert(!cv.detectColor(im,0,0,4,4,CVColor(k)).ok);++count;
 }
 uint8_t p[]={255,0,0,255,0,25,255,255,255,0,0,255};CVColorImage a(p,4,1,12,sizeof(p));auto res=cv.detectColor(a,0,0,4,1,CVColor::RED,50);assert(res&&res.matched==2&&res.percent==50);assert(!cv.detectColor(a,0,0,4,1,CVColor::RED,51));assert(cv.detectColor(a,0,0,2,1,CVHSVRange{340,20,100,255,100,255},100));++count;
 printf("PASS: %d color test groups\n",count);
}
