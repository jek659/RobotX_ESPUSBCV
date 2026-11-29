#include "RobotX_CV2.h"
#include <stdlib.h>
#include <string.h>
#include <new>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif

namespace {
void* allocate(size_t n) {
#if defined(ARDUINO_ARCH_ESP32)
    // Large CV workspaces must not compete for the internal USB/DMA heap.
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(n);
#endif
}
void deallocate(void* p) {
#if defined(ARDUINO_ARCH_ESP32)
    heap_caps_free(p);
#else
    free(p);
#endif
}
int clamp(int v, int high) { return v < 0 ? 0 : (v > high ? high : v); }
uint8_t choose(uint8_t a, uint8_t b, bool maximum) { return maximum ? (a>b?a:b) : (a<b?a:b); }
}

CVImage::operator bool() const {
    if (!data || !width || !height || width > 65535 || height > 65535 || stride < width) return false;
    if (size < width || size_t(height-1) > (size-width)/stride) return false;
    return true;
}
RobotX_CV2::~RobotX_CV2() { release(); }
void RobotX_CV2::release() {
    deallocate(scratch_); deallocate(queue_); deallocate(visited_); deallocate(points_); deallocate(contours_);
    scratch_=nullptr; queue_=nullptr; visited_=nullptr; points_=nullptr; contours_=nullptr;
    scratchCap_=queueCap_=visitedCap_=pointsCap_=contoursCap_=0;
    deallocate(arucoHull_); deallocate(markers_);
    arucoHull_=nullptr; markers_=nullptr; hullCap_=markersCap_=0;
    error_="";
}
bool RobotX_CV2::check(CVImage image) {
    error_ = "";
    if (!image) { error_="Invalid GRAY8 image"; return false; }
    return true;
}
bool RobotX_CV2::ensure(void*& ptr, size_t& capacity, size_t bytes) {
    if (bytes <= capacity) return true;
    // Workspaces never need their previous contents when growing.
    deallocate(ptr); ptr=nullptr; capacity=0;
    ptr=allocate(bytes);
    if (!ptr) { error_="Not enough workspace memory (PSRAM on ESP32)"; return false; }
    capacity=bytes; return true;
}
bool RobotX_CV2::threshold(CVImage im, uint8_t level, bool inverse) {
    if (!check(im)) return false;
    for (uint32_t y=0;y<im.height;++y) {
        uint8_t* p=im.row(y);
        for (uint32_t x=0;x<im.width;++x) p[x]=((p[x]>=level)!=inverse)?255:0;
    }
    return true;
}
bool RobotX_CV2::invert(CVImage im) {
    if (!check(im)) return false;
    for (uint32_t y=0;y<im.height;++y) for (uint32_t x=0;x<im.width;++x) im.row(y)[x]=255-im.row(y)[x];
    return true;
}
CVImage RobotX_CV2::crop(CVImage im,uint32_t x,uint32_t y,uint32_t w,uint32_t h) {
    if (!check(im)) return {};
    if (!w || !h || x>=im.width || y>=im.height || w>im.width-x || h>im.height-y) {
        error_="Crop outside image"; return {};
    }
    return CVImage(im.row(y)+x,w,h,im.stride,size_t(h-1)*im.stride+w);
}
bool RobotX_CV2::blur(CVImage im, uint8_t radius) {
    if (!check(im)) return false;
    if (radius>8) { error_="Radius must be 0..8"; return false; }
    if (!radius) return true;
    const int w=im.width,h=im.height,r=radius,k=2*r+1,div=k*k;
    const size_t n=size_t(w)*h;
    if (n>SIZE_MAX/sizeof(uint16_t)) {error_="Image too large";return false;}
    void* tmp=scratch_; bool ok=ensure(tmp,scratchCap_,n*sizeof(uint16_t)); scratch_=static_cast<uint8_t*>(tmp); if(!ok)return false;
    uint16_t* sums=reinterpret_cast<uint16_t*>(scratch_);
    // Horizontal sums, then vertical sums. O(width*height), independent of radius.
    for (int y=0;y<h;++y) {
        const uint8_t* p=im.row(y); int sum=0;
        for (int i=-r;i<=r;++i) sum+=p[clamp(i,w-1)];
        for (int x=0;x<w;++x) {
            sums[size_t(y)*w+x]=uint16_t(sum);
            sum+=int(p[clamp(x+r+1,w-1)])-int(p[clamp(x-r,w-1)]);
        }
    }
    for (int x=0;x<w;++x) {
        int sum=0; for(int i=-r;i<=r;++i) sum+=sums[size_t(clamp(i,h-1))*w+x];
        for (int y=0;y<h;++y) {
            im.row(y)[x]=uint8_t((sum+div/2)/div);
            sum+=int(sums[size_t(clamp(y+r+1,h-1))*w+x])-int(sums[size_t(clamp(y-r,h-1))*w+x]);
        }
    }
    return true;
}
bool RobotX_CV2::morphology(CVImage im,uint8_t radius,bool maximum) {
    if (!check(im)) return false;
    if(radius>8){error_="Radius must be 0..8";return false;} if(!radius)return true;
    const int w=im.width,h=im.height,r=radius; const size_t n=size_t(w)*h;
    void* tmp=scratch_; bool ok=ensure(tmp,scratchCap_,n); scratch_=static_cast<uint8_t*>(tmp); if(!ok)return false;
    for(int y=0;y<h;++y) {
        const uint8_t* p=im.row(y);
        for(int x=0;x<w;++x) {uint8_t v=p[x];for(int i=-r;i<=r;++i)v=choose(v,p[clamp(x+i,w-1)],maximum);scratch_[size_t(y)*w+x]=v;}
    }
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
        uint8_t v=scratch_[size_t(y)*w+x];
        for(int i=-r;i<=r;++i)v=choose(v,scratch_[size_t(clamp(y+i,h-1))*w+x],maximum);
        im.row(y)[x]=v;
    }
    return true;
}
bool RobotX_CV2::erode(CVImage im,uint8_t r){return morphology(im,r,false);}
bool RobotX_CV2::dilate(CVImage im,uint8_t r){return morphology(im,r,true);}
bool RobotX_CV2::sobel(CVImage im) {
    if (!check(im)) return false;
    const uint32_t w=im.width,h=im.height; const size_t n=size_t(w)*h;
    void* tmp=scratch_; bool ok=ensure(tmp,scratchCap_,n); scratch_=static_cast<uint8_t*>(tmp); if(!ok)return false;
    memset(scratch_,0,n);
    for(uint32_t y=1;y+1<h;++y) {
        const uint8_t *a=im.row(y-1),*b=im.row(y),*c=im.row(y+1);
        for(uint32_t x=1;x+1<w;++x) {
            int gx=int(a[x+1])-a[x-1]+2*(int(b[x+1])-b[x-1])+int(c[x+1])-c[x-1];
            int gy=int(c[x-1])+2*c[x]+c[x+1]-a[x-1]-2*a[x]-a[x+1];
            int v=abs(gx)+abs(gy); scratch_[size_t(y)*w+x]=uint8_t(v>255?255:v);
        }
    }
    for(uint32_t y=0;y<h;++y) memcpy(im.row(y),scratch_+size_t(y)*w,w);
    return true;
}
CVCenter RobotX_CV2::findCenter(CVImage im,uint8_t level) {
    CVCenter result; if(!check(im))return result;
    uint64_t sx=0,sy=0; uint32_t count=0;
    for(uint32_t y=0;y<im.height;++y){const uint8_t* p=im.row(y);for(uint32_t x=0;x<im.width;++x)if(p[x]>=level){sx+=x;sy+=y;++count;}}
    if(count){result.found=true;result.area=count;result.x=float(double(sx)/count);result.y=float(double(sy)/count);}
    return result;
}
CVContours RobotX_CV2::findContours(CVImage im,uint32_t minArea,uint8_t level,uint8_t connectivity,uint16_t maxContours) {
    CVContours result; if(!check(im))return result;
    if(!minArea || !maxContours || (connectivity!=4 && connectivity!=8)){error_="Invalid contour parameters";return result;}
    const uint32_t w=im.width,h=im.height,n=w*h;
    if(size_t(n)>SIZE_MAX/sizeof(uint32_t) || size_t(n)>SIZE_MAX/sizeof(CVPoint)){error_="Image too large";return result;}
    const size_t visitBytes=size_t(n)/8+(n%8!=0);
    void* p=queue_; bool ok=ensure(p,queueCap_,size_t(n)*sizeof(uint32_t));queue_=static_cast<uint32_t*>(p);if(!ok)return result;
    p=visited_;ok=ensure(p,visitedCap_,visitBytes);visited_=static_cast<uint8_t*>(p);if(!ok)return result;
    p=points_;ok=ensure(p,pointsCap_,size_t(n)*sizeof(CVPoint));points_=static_cast<CVPoint*>(p);if(!ok)return result;
    p=contours_;ok=ensure(p,contoursCap_,size_t(maxContours)*sizeof(CVContour));contours_=static_cast<CVContour*>(p);if(!ok)return result;
    memset(visited_,0,visitBytes);
    const auto seen=[this](uint32_t i){return (visited_[i>>3] & (1u<<(i&7)))!=0;};
    const auto mark=[this](uint32_t i){visited_[i>>3]|=uint8_t(1u<<(i&7));};
    uint32_t pointCount=0, count=0;
    for(uint32_t start=0;start<n;++start) {
        const uint32_t x0=start%w,y0=start/w;
        if(seen(start) || im.row(y0)[x0]<level)continue;
        uint32_t head=0,tail=0;queue_[tail++]=start;mark(start);
        uint32_t xmin=x0,xmax=x0,ymin=y0,ymax=y0;uint64_t sx=0,sy=0;
        const uint32_t offset=pointCount; const bool store=count<maxContours;
        while(head<tail) {
            const uint32_t pos=queue_[head++],x=pos%w,y=pos/w;
            sx+=x;sy+=y;if(x<xmin)xmin=x;if(x>xmax)xmax=x;if(y<ymin)ymin=y;if(y>ymax)ymax=y;
            bool boundary=false;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
                if(!dx&&!dy)continue;
                const bool orthogonal=(!dx || !dy);
                if(!orthogonal && connectivity==4)continue;
                int nx=int(x)+dx,ny=int(y)+dy;
                if(nx<0 || ny<0 || nx>=int(w) || ny>=int(h) || im.row(ny)[nx]<level) {if(orthogonal)boundary=true;continue;}
                uint32_t ni=uint32_t(ny)*w+uint32_t(nx);
                if(!seen(ni)){mark(ni);queue_[tail++]=ni;}
            }
            if(boundary && store)points_[pointCount++]={uint16_t(x),uint16_t(y)};
        }
        if(tail<minArea){pointCount=offset;continue;}
        if(!store){result.truncated=true;continue;}
        CVContour c; c.box={xmin,ymin,xmax-xmin+1,ymax-ymin+1};
        c.center.found=true;c.center.area=tail;c.center.x=float(double(sx)/tail);c.center.y=float(double(sy)/tail);
        c.pointOffset=offset;c.pointCount=pointCount-offset;new (contours_+count) CVContour(c); ++count;
    }
    result.data=contours_;result.points=points_;result.count=count;result.pointCount=pointCount;result.ok=true;
    return result;
}
