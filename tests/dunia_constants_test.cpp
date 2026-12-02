#include "dunia_conversion.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
using namespace fc4;
int main(){
    float f[28]{};for(unsigned i=0;i<4;++i)f[i*5]=1;
    f[16]=0.25f;f[17]=-0.125f;f[20]=64;f[21]=36;f[24]=3;
    unsigned char bytes[112]{};std::memcpy(bytes,f,112);
    DuniaTemporalRaw raw;
    assert(!decodeDuniaTemporal(bytes,111,raw));
    assert(decodeDuniaTemporal(bytes,112,raw)&&raw.jitter[0]==.25f&&raw.sceneSize[0]==64&&raw.temporal[0]==3);
    sl::float4x4 id{};for(unsigned i=0;i<4;++i)id[i]={float(i==0),float(i==1),float(i==2),float(i==3)};
    CameraTransforms camera{id,id,id,id};
    DuniaConvention c{};sl::Constants out{};out.jitterOffset={9,9};
    assert(!convertDuniaTemporal(raw,c,camera,64,36,out)&&out.jitterOffset.x==9);
    c.storage=MatrixStorage::rowMajor;c.jitterUnits=JitterUnits::pixels;c.verified=c.unjitteredMatrix=c.jitterYDown=c.jitterSignMatches=true;
    assert(convertDuniaTemporal(raw,c,camera,64,36,out)&&out.jitterOffset.x==.25f&&out.jitterOffset.y==-.125f);
    raw.currentToPrev[0]=2;assert(!convertDuniaTemporal(raw,c,camera,64,36,out));raw.currentToPrev[0]=1;
    raw.jitter[0]=std::numeric_limits<float>::quiet_NaN();assert(!convertDuniaTemporal(raw,c,camera,64,36,out));
    raw.jitter[0]=.25f/64;raw.jitter[1]=.125f/36;c.jitterUnits=JitterUnits::uv;c.jitterYDown=false;
    assert(convertDuniaTemporal(raw,c,camera,64,36,out)&&std::abs(out.jitterOffset.x-.25f)<1e-6f&&std::abs(out.jitterOffset.y+.125f)<1e-6f);
    camera.previousWorldToView[3].x=2;raw.currentToPrev[3]=2;c.storage=MatrixStorage::columnMajor;
    assert(convertDuniaTemporal(raw,c,camera,64,36,out));
    c.storage=MatrixStorage::rowMajor;assert(!convertDuniaTemporal(raw,c,camera,64,36,out));
}
