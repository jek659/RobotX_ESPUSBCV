#include "RobotX_CV2.h"
#include <cmath>
#include <algorithm>
CVColorImage::operator bool() const {
    if (!data || !width || !height || width>65535 || height>65535 ||
        (order!=CVColorOrder::RGB && order!=CVColorOrder::BGR)) return false;
    const size_t rowBytes=size_t(width)*3;
    return stride>=rowBytes && size>=rowBytes && size_t(height-1)<=(size-rowBytes)/stride;
}
CVColorResult RobotX_CV2::detectColor(CVColorImage im,int x1,int y1,int x2,int y2,CVColor color,float minPercent) {
    CVHSVRange r;
    switch(color) {
      case CVColor::RED:     r={345,15,80,255,55,255}; break;
      case CVColor::ORANGE:  r={16,44,80,255,55,255}; break;
      case CVColor::YELLOW:  r={45,70,80,255,55,255}; break;
      case CVColor::GREEN:   r={71,165,80,255,45,255}; break;
      case CVColor::CYAN:    r={166,195,80,255,55,255}; break;
      case CVColor::BLUE:    r={196,255,80,255,45,255}; break;
      case CVColor::MAGENTA: r={256,344,80,255,55,255}; break;
      case CVColor::WHITE:   r={0,359,0,65,200,255}; break;
      case CVColor::BLACK:   r={0,359,0,255,0,44}; break;
      case CVColor::GRAY:    r={0,359,0,65,45,199}; break;
      default: error_="Unknown color";return {};
    }
    return detectColor(im,x1,y1,x2,y2,r,minPercent);
}
CVColorResult RobotX_CV2::detectColor(CVColorImage im,int x1,int y1,int x2,int y2,CVHSVRange r,float minPercent) {
    CVColorResult out; error_="";
    if(!im){error_="Expected RGB888 or BGR888 image";return out;}
    if(x1<0||y1<0||x2<=x1||y2<=y1||uint32_t(x2)>im.width||uint32_t(y2)>im.height){error_="ROI outside image or empty";return out;}
    if(!(minPercent>=0 && minPercent<=100)||r.hMin>359||r.hMax>359||r.sMin>r.sMax||r.vMin>r.vMax){error_="Invalid HSV range or percent";return out;}
    out.total=uint32_t(x2-x1)*uint32_t(y2-y1);
    for(int y=y1;y<y2;++y){
      const uint8_t* p=im.data+size_t(y)*im.stride+size_t(x1)*3;
      for(int x=x1;x<x2;++x,p+=3){
        const int red=p[im.order==CVColorOrder::RGB?0:2],g=p[1],b=p[im.order==CVColorOrder::RGB?2:0];
        const int v=std::max(red,std::max(g,b)),d=v-std::min(red,std::min(g,b));
        if(v<r.vMin||v>r.vMax)continue;
        const int s=v?(255*d+v/2)/v:0;
        if(s<r.sMin||s>r.sMax)continue;
        int h=0;
        if(d){if(v==red)h=60*(g-b)/d;else if(v==g)h=120+60*(b-red)/d;else h=240+60*(red-g)/d;if(h<0)h+=360;}
        if(r.hMin<=r.hMax?(h>=r.hMin&&h<=r.hMax):(h>=r.hMin||h<=r.hMax))++out.matched;
      }
    }
    out.percent=100.0f*float(out.matched)/float(out.total);
    out.ok=true;out.found=out.percent>=minPercent;return out;
}
