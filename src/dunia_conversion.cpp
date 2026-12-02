#include "dunia_conversion.hpp"
#include <cmath>
#include <algorithm>
namespace fc4 {
bool convertDuniaTemporal(const DuniaTemporalRaw& raw,const DuniaConvention& c,const CameraTransforms& camera,
    uint32_t w,uint32_t h,sl::Constants& out) noexcept {
    if(!c.verified||!c.unjitteredMatrix||c.storage==MatrixStorage::unknown||c.jitterUnits==JitterUnits::unknown||
       !w||!h||c.jitterX>=4||c.jitterY>=4||c.jitterX==c.jitterY)return false;
    sl::Constants proposed=out;
    if(!cameraMatrices(camera,proposed))return false;
    for(unsigned i=0;i<4;++i){
        auto r=proposed.clipToPrevClip[i];
        float reference[]{r.x,r.y,r.z,r.w};
        for(unsigned j=0;j<4;++j){
            auto v=raw.currentToPrev[c.storage==MatrixStorage::rowMajor?i*4+j:j*4+i];
            if(!std::isfinite(v)||std::abs(v-reference[j])>1e-4f*std::max(1.f,std::abs(reference[j])))return false;
        }
    }
    float x=raw.jitter[c.jitterX],y=raw.jitter[c.jitterY];
    switch(c.jitterUnits){
      case JitterUnits::pixels:break;
      case JitterUnits::uv:x*=w;y*=h;break;
      case JitterUnits::ndc:x*=0.5f*w;y*=0.5f*h;break;
      default:return false;
    }
    if(!c.jitterYDown)y=-y;
    if(!c.jitterSignMatches){x=-x;y=-y;}
    if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>0.5f||std::abs(y)>0.5f)return false;
    proposed.jitterOffset={x,y};out=proposed;return true;
}
}
