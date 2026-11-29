#include "RobotX_CV2.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <random>
int main(){
 RobotX_CV2 cv; unsigned cases=0; std::mt19937 rng(7);
 for(int h: {1,2,5,9})for(int w:{1,2,6,11})for(int r:{0,1,2,8})for(int op=0;op<3;op++){
  int stride=w+3;std::vector<uint8_t> src(stride*h,231);for(int y=0;y<h;y++)for(int x=0;x<w;x++)src[y*stride+x]=rng()%256;
  auto out=src; CVImage im(out.data(),w,h,stride,out.size());
  assert(op==0?cv.blur(im,r):op==1?cv.erode(im,r):cv.dilate(im,r));
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   int v=op==1?255:0;for(int dy=-r;dy<=r;dy++)for(int dx=-r;dx<=r;dx++){
    int p=src[std::max(0,std::min(h-1,y+dy))*stride+std::max(0,std::min(w-1,x+dx))];
    if(op==0)v+=p;else if(op==1)v=std::min(v,p);else v=std::max(v,p);
   }int k=(2*r+1)*(2*r+1);if(op==0)v=(v+k/2)/k;assert(im.at(x,y)==v);
  }for(int y=0;y<h;y++)for(int x=w;x<stride;x++)assert(out[y*stride+x]==231);++cases;
 }
 uint8_t a[]={0,100,128,255,42, 1,127,129,200,42};CVImage im(a,4,2,5,sizeof(a));
 assert(cv.threshold(im,128));assert(a[0]==0&&a[2]==255&&a[4]==42);assert(cv.invert(im));assert(a[0]==255&&a[2]==0&&a[4]==42);++cases;
 auto roi=cv.crop(im,1,0,2,2);assert(roi&&roi.stride==5&&roi.size==7);assert(cv.invert(roi));assert(a[1]==0&&a[2]==255&&a[4]==42);assert(!cv.crop(im,3,0,2,1));++cases;
 uint8_t b[25]={};for(int y=0;y<5;y++)for(int x=2;x<5;x++)b[y*5+x]=255;CVImage edge(b,5,5,5,25);assert(cv.sobel(edge));assert(edge.at(1,2)==255&&edge.at(2,2)==255&&edge.at(3,2)==0&&edge.at(1,0)==0);++cases;
 uint8_t c[35]={};for(int y=1;y<=3;y++)for(int x=1;x<=3;x++)c[y*7+x]=255;c[4*7+5]=255;CVImage mask(c,7,5,7,35);
 auto ctr=cv.findCenter(mask);assert(ctr&&ctr.area==10&&fabs(ctr.x-2.3f)<.001&&fabs(ctr.y-2.2f)<.001);
 auto cs=cv.findContours(mask);assert(cs&&cs.count==2&&cs.pointCount==9&&cs[0].center.area==9&&cs[0].pointCount==8&&cs[1].pointCount==1);assert(cs[0].box.x==1&&cs[0].box.width==3);for(unsigned i=0;i<cs[0].pointCount;i++){auto pt=cs.points[cs[0].pointOffset+i];assert(pt.x!=2||pt.y!=2);}assert(cv.findContours(mask,2).count==1);auto limited=cv.findContours(mask,1,128,8,1);assert(limited.count==1&&limited.truncated);++cases;
 uint8_t d[]={255,0,0,255}; CVImage diag(d,2,2,2,4);assert(cv.findContours(diag,1,128,4).count==2);assert(cv.findContours(diag,1,128,8).count==1);++cases;
 uint8_t z[9]={};CVImage blank(z,3,3,3,9);assert(!cv.findCenter(blank));assert(cv.findContours(blank).count==0);assert(!cv.threshold(CVImage(z,3,3,3,8)));assert(!cv.blur(blank,9));++cases;
 struct FakeVision {uint8_t* data;uint32_t width,height;size_t stride,size;uint8_t channels;};FakeVision f{z,3,3,3,9,1};assert(cv.invert(f));f.channels=3;assert(!cv.invert(f));++cases;
 cv.release();assert(cv.sobel(blank));++cases;
 printf("PASS: %u test groups\n",cases);
}
