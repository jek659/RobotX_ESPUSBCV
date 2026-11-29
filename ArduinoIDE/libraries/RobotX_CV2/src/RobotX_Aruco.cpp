#include "RobotX_CV2.h"
#include "aruco_codes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
namespace {
int64_t cross(CVPoint a,CVPoint b,CVPoint c){return int64_t(int(b.x)-a.x)*(int(c.y)-a.y)-int64_t(int(b.y)-a.y)*(int(c.x)-a.x);}
int64_t area2(const CVPoint* p,size_t n){int64_t a=0;for(size_t i=0;i<n;++i){auto q=p[(i+1)%n];a+=int64_t(p[i].x)*q.y-int64_t(p[i].y)*q.x;}return a;}
size_t hull(CVPoint* p,size_t n,CVPoint* h){
    std::sort(p,p+n,[](CVPoint a,CVPoint b){return a.x==b.x?a.y<b.y:a.x<b.x;});
    size_t k=0;
    for(size_t i=0;i<n;++i){while(k>=2&&cross(h[k-2],h[k-1],p[i])<=0)--k;h[k++]=p[i];}
    size_t t=k+1;
    for(size_t i=n-1;i>0;--i){CVPoint q=p[i-1];while(k>=t&&cross(h[k-2],h[k-1],q)<=0)--k;h[k++]=q;}
    return k?k-1:0;
}
bool quad(CVPoint* h,size_t n,uint16_t minSide,CVPointF* q){
    if(n<4)return false;
    const int64_t original=area2(h,n);if(original<=0)return false;
    while(n>4){size_t best=0;int64_t cost=INT64_MAX;for(size_t i=0;i<n;++i){int64_t v=cross(h[(i+n-1)%n],h[i],h[(i+1)%n]);if(v<cost){cost=v;best=i;}}memmove(h+best,h+best+1,(n-best-1)*sizeof(CVPoint));--n;}
    if(double(area2(h,4))<0.82*double(original))return false;
    int start=0;for(int i=1;i<4;++i)if(int(h[i].x)+h[i].y<int(h[start].x)+h[start].y)start=i;
    float shortest=1e30f,longest=0;
    for(int i=0;i<4;++i){auto a=h[(start+i)%4],b=h[(start+i+1)%4];q[i].x=a.x;q[i].y=a.y;float dx=float(a.x)-b.x,dy=float(a.y)-b.y;float s=dx*dx+dy*dy;shortest=std::min(shortest,s);longest=std::max(longest,s);}
    return shortest>=float(minSide-1)*(minSide-1)&&longest<=16*shortest;
}
// Fit straight outer edges to the central part of each side. Intersect fitted
// lines to reduce hull simplification error on blurred/perspective corners.
void refine(const CVPoint* p,size_t n,CVPointF* q){
    float a[4],b[4],c[4];
    for(int i=0;i<4;++i){
      auto u=q[i],v=q[(i+1)%4];float dx=v.x-u.x,dy=v.y-u.y,len=std::sqrt(dx*dx+dy*dy);
      float tx=dx/len,ty=dy/len,nx=-ty,ny=tx;
      float band=std::max(1.5f,std::min(5.0f,len*.045f));
      double st=0,sd=0,stt=0,stdt=0;unsigned count=0;
      for(size_t j=0;j<n;++j){float x=p[j].x-u.x,y=p[j].y-u.y,t=x*tx+y*ty,d=x*nx+y*ny;if(t<len*.18f||t>len*.82f||std::fabs(d)>band)continue;st+=t;sd+=d;stt+=double(t)*t;stdt+=double(t)*d;++count;}
      double det=count*stt-st*st;if(count<5||det<1)return;
      float slope=float((count*stdt-st*sd)/det),offset=float((sd-slope*st)/count);
      a[i]=nx-slope*tx;b[i]=ny-slope*ty;c[i]=a[i]*u.x+b[i]*u.y+offset;
    }
    CVPointF z[4];
    for(int i=0;i<4;++i){int j=(i+3)%4;float det=a[j]*b[i]-a[i]*b[j];if(std::fabs(det)<.15f)return;z[i].x=(c[j]*b[i]-c[i]*b[j])/det;z[i].y=(a[j]*c[i]-a[i]*c[j])/det;float dx=z[i].x-q[i].x,dy=z[i].y-q[i].y;if(dx*dx+dy*dy>144)return;}
    for(int i=0;i<4;++i)q[i]=z[i];
}
struct Warp {
    float a,b,c,d,e,f,g,h;
    bool init(const CVPointF* q){
      float dx1=q[1].x-q[2].x,dx2=q[3].x-q[2].x,dx3=q[0].x-q[1].x+q[2].x-q[3].x;
      float dy1=q[1].y-q[2].y,dy2=q[3].y-q[2].y,dy3=q[0].y-q[1].y+q[2].y-q[3].y;
      float det=dx1*dy2-dx2*dy1;if(std::fabs(det)<1e-5f)return false;
      g=(dx3*dy2-dx2*dy3)/det;h=(dx1*dy3-dx3*dy1)/det;
      a=q[1].x-q[0].x+g*q[1].x;b=q[3].x-q[0].x+h*q[3].x;c=q[0].x;
      d=q[1].y-q[0].y+g*q[1].y;e=q[3].y-q[0].y+h*q[3].y;f=q[0].y;
      return 1+g>0.01f&&1+h>0.01f&&1+g+h>0.01f;
    }
    CVPointF at(float u,float v)const{float z=g*u+h*v+1;CVPointF p;p.x=(a*u+b*v+c)/z;p.y=(d*u+e*v+f)/z;return p;}
};
int otsu(CVImage im){
    uint32_t hist[256]={};uint64_t sum=0,n=uint64_t(im.width)*im.height;
    for(uint32_t y=0;y<im.height;++y){auto p=im.row(y);for(uint32_t x=0;x<im.width;++x){++hist[p[x]];sum+=p[x];}}
    uint64_t left=0,ls=0;double best=-1;int threshold=-1;
    for(int t=0;t<255;++t){left+=hist[t];ls+=uint64_t(t)*hist[t];if(!left||left==n)continue;double a=double(ls)/left-double(sum-ls)/(n-left);double score=double(left)*double(n-left)*a*a;if(score>best){best=score;threshold=t;}}
    return threshold;
}
int pop(uint64_t v){return __builtin_popcountll(v);}
bool readMarker(CVImage im,const Warp& warp,int bits,const uint64_t (*codes)[4],uint8_t maxErrors,CVArucoMarker& marker,int& rotation){
    const int n=bits+2;uint8_t values[64];int lo=255,hi=0;
    for(int y=0;y<n;++y)for(int x=0;x<n;++x){
      int sum=0;
      for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){auto p=warp.at((x+0.5f+0.19f*dx)/n,(y+0.5f+0.19f*dy)/n);int ix=int(p.x+0.5f),iy=int(p.y+0.5f);if(ix<0||iy<0||ix>=int(im.width)||iy>=int(im.height))return false;sum+=im.row(iy)[ix];}
      int v=(sum+4)/9;values[y*n+x]=uint8_t(v);lo=std::min(lo,v);hi=std::max(hi,v);
    }
    if(hi-lo<45)return false;
    int th=(lo+hi)/2;uint64_t code=0;int borderErrors=0;
    for(int y=0;y<n;++y)for(int x=0;x<n;++x){bool white=values[y*n+x]>th;if(x==0||y==0||x==n-1||y==n-1){if(white)++borderErrors;}else if(white)code|=uint64_t(1)<<((y-1)*bits+x-1);}
    if(borderErrors>0)return false;
    // A white quiet zone along the outside of the black border reduces false positives.
    int whiteOutside=0, outside=0;
    for(int side=0;side<4;++side)for(int j=1;j<=3;++j){float t=j/4.0f,edge=0.4f/n,u,v;if(side==0){u=t;v=-edge;}else if(side==1){u=1+edge;v=t;}else if(side==2){u=t;v=1+edge;}else{u=-edge;v=t;}auto p=warp.at(u,v);int x=int(p.x+0.5f),y=int(p.y+0.5f);if(x>=0&&y>=0&&x<int(im.width)&&y<int(im.height)){++outside;if(im.row(y)[x]>th)++whiteOutside;}}
    if(outside<8||whiteOutside*4<outside*3)return false;
    int best=100,id=-1,rot=0,ties=0;
    for(int i=0;i<50;++i)for(int r=0;r<4;++r){int dist=pop(code^codes[i][r]);if(dist<best){best=dist;id=i;rot=r;ties=1;}else if(dist==best)++ties;}
    if(best>maxErrors||ties!=1)return false;
    marker.id=id;marker.bitErrors=uint8_t(best);marker.center=warp.at(.5f,.5f);rotation=rot;return true;
}
}
CVArucoResult RobotX_CV2::detectAruco(CVImage im,CVArucoDictionary dictionary,uint16_t minSide,uint8_t maxBitErrors,uint16_t maxMarkers){
    CVArucoResult out;if(!check(im))return out;
    int bits=0;const uint64_t (*codes)[4]=nullptr;
    switch(dictionary){case CVArucoDictionary::DICT_4X4_50:bits=4;codes=codes4;break;case CVArucoDictionary::DICT_5X5_50:bits=5;codes=codes5;break;case CVArucoDictionary::DICT_6X6_50:bits=6;codes=codes6;break;default:break;}
    if(!bits||minSide<12||!maxMarkers||maxMarkers>64||maxBitErrors>1){error_="Invalid ArUco parameters";return out;}
    // 1-byte mask plus existing connected-components workspaces. Never modifies input.
    size_t n=size_t(im.width)*im.height;int th=otsu(im);if(th<0){out.ok=true;return out;}
    void* p=scratch_;bool ok=ensure(p,scratchCap_,n);scratch_=static_cast<uint8_t*>(p);if(!ok)return out;
    for(uint32_t y=0;y<im.height;++y){auto src=im.row(y);auto dst=scratch_+size_t(y)*im.width;for(uint32_t x=0;x<im.width;++x)dst[x]=src[x]<=th?255:0;}
    CVImage mask(scratch_,im.width,im.height,im.width,n);
    CVContours c=findContours(mask,minSide,128,8,256);if(!c)return out;
    out.truncated=c.truncated;
    p=markers_;ok=ensure(p,markersCap_,size_t(maxMarkers)*sizeof(CVArucoMarker));markers_=static_cast<CVArucoMarker*>(p);if(!ok)return out;
    for(uint32_t i=0;i<c.count;++i){
      const auto& obj=c[i];const auto b=obj.box;
      if(b.width<minSide||b.height<minSide||b.x==0||b.y==0||b.x+b.width>=im.width||b.y+b.height>=im.height||obj.pointCount<4)continue;
      if(size_t(obj.pointCount)>SIZE_MAX/(2*sizeof(CVPoint))){error_="Contour too large";return {};}
      p=arucoHull_;ok=ensure(p,hullCap_,2*size_t(obj.pointCount)*sizeof(CVPoint));arucoHull_=static_cast<CVPoint*>(p);if(!ok)return {};
      size_t k=hull(points_+obj.pointOffset,obj.pointCount,arucoHull_);
      CVPointF q[4];if(!quad(arucoHull_,k,minSide,q))continue;
      refine(points_+obj.pointOffset,obj.pointCount,q);
      Warp w;if(!w.init(q))continue;CVArucoMarker m;int rot=0;
      if(!readMarker(im,w,bits,codes,maxBitErrors,m,rot))continue;
      for(int j=0;j<4;++j)m.corners[j]=q[(j+rot)%4];
      if(out.count==maxMarkers){out.truncated=true;continue;}
      new(markers_+out.count) CVArucoMarker(m);++out.count;
    }
    out.data=markers_;out.ok=true;return out;
}
