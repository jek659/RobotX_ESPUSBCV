#include "RobotX_CV2.h"
#include <cstdio>
#include <vector>
#include <cstdlib>
int main(int argc,char**argv){if(argc!=3)return 1;FILE*f=fopen(argv[1],"rb");if(!f)return 2;std::vector<uint8_t> data(320*240);if(fread(data.data(),1,data.size(),f)!=data.size())return 3;fclose(f);RobotX_CV2 cv;auto r=cv.detectAruco(CVImage(data.data(),320,240,320,data.size()),CVArucoDictionary(atoi(argv[2])));if(!r.ok){fprintf(stderr,"%s\n",cv.lastError());return 4;}for(unsigned i=0;i<r.count;++i){auto m=r[i];printf("%d %.3f %.3f",m.id,m.center.x,m.center.y);for(auto p:m.corners)printf(" %.3f %.3f",p.x,p.y);puts("");} }
