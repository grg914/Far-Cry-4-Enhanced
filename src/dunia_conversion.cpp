#include "dunia_conversion.hpp"
#include <cmath>
#include <algorithm>
#include "render_geometry.hpp"
namespace fc4 {
bool convertDuniaTemporal(const DuniaTemporalRaw& raw,const DuniaConvention& c,const CameraTransforms& camera,
    uint32_t w,uint32_t h,sl::Constants& out) noexcept {
    if(!c.verified||!c.unjitteredMatrix||(c.storage!=MatrixStorage::rowMajor&&c.storage!=MatrixStorage::columnMajor)||c.jitterUnits==JitterUnits::unknown||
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

namespace {
bool scalar(float x) noexcept {return std::isfinite(x)&&x!=sl::INVALID_FLOAT;}
bool vector(sl::float3 v) noexcept {return scalar(v.x)&&scalar(v.y)&&scalar(v.z);}
double dot(sl::float3 a,sl::float3 b) noexcept {return double(a.x)*b.x+double(a.y)*b.y+double(a.z)*b.z;}
bool unit(sl::float3 v) noexcept {return vector(v)&&std::abs(dot(v,v)-1.)<=1e-3;}
bool flag(sl::Boolean b) noexcept {return b==sl::Boolean::eTrue||b==sl::Boolean::eFalse;}
bool sceneComponent(float value,uint32_t extent,SceneSizeUnits units) noexcept {
    if(!scalar(value)||value<=0)return false;
    double expected=units==SceneSizeUnits::pixels?double(extent):1./extent;
    return std::abs(double(value)-expected)<=expected*1e-5;
}
}
TemporalAssembly assembleDuniaFrameConstants(const DuniaTemporalRaw& raw,const DuniaConvention& c,const CameraTransforms& camera,
    const DuniaFrameEvidence& e,sl::Constants& out) noexcept {
    using A=TemporalAssembly;
    if(!c.verified||!e.sceneVerified||!e.cameraVerified||!e.depthVerified||!e.motionVerified||!e.sameFrameVerified)return A::missingEvidence;
    if(e.frame!=e.temporalFrame||e.frame!=e.cameraFrame||e.frame!=e.colorFrame||e.frame!=e.depthFrame||e.frame!=e.motionFrame)return A::frameMismatch;
    if(!compatibleRenderGeometry(e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight)||
       (e.sceneUnits!=SceneSizeUnits::pixels&&e.sceneUnits!=SceneSizeUnits::reciprocalPixels)||
       e.sceneX>=4||e.sceneY>=4||e.sceneX==e.sceneY||
       !sceneComponent(raw.sceneSize[e.sceneX],e.renderWidth,e.sceneUnits)||
       !sceneComponent(raw.sceneSize[e.sceneY],e.renderHeight,e.sceneUnits))return A::geometryMismatch;
    if(!compatibleCameraGeometry(e.aspect,e.verticalFov,e.outputWidth,e.outputHeight)||
       !scalar(e.nearPlane)||!scalar(e.farPlane)||e.nearPlane<=0||e.farPlane<=e.nearPlane||
       !vector(e.position)||!unit(e.up)||!unit(e.right)||!unit(e.forward)||
       std::abs(dot(e.up,e.right))>1e-3||std::abs(dot(e.up,e.forward))>1e-3||std::abs(dot(e.right,e.forward))>1e-3)return A::invalidCamera;
    if(!flag(e.depthInverted)||!flag(e.cameraMotionIncluded)||!flag(e.motionDilated)||!flag(e.motionJittered)||!flag(e.reset)||
       (e.cameraMotionIncluded==sl::Boolean::eFalse&&!scalar(e.motionInvalidValue)))return A::invalidMotionDepth;
    sl::Constants proposed{};
    if(!motionScale(e.motionUnits,e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight,e.previousMinusCurrent,e.motionYDown,proposed.mvecScale))return A::invalidMotionDepth;
    if(!convertDuniaTemporal(raw,c,camera,e.renderWidth,e.renderHeight,proposed))return A::invalidTemporal;
    proposed.cameraPos=e.position;proposed.cameraUp=e.up;proposed.cameraRight=e.right;proposed.cameraFwd=e.forward;
    proposed.cameraNear=e.nearPlane;proposed.cameraFar=e.farPlane;proposed.cameraFOV=e.verticalFov;proposed.cameraAspectRatio=e.aspect;
    proposed.depthInverted=e.depthInverted;proposed.cameraMotionIncluded=e.cameraMotionIncluded;proposed.motionVectors3D=sl::Boolean::eFalse;
    proposed.motionVectorsDilated=e.motionDilated;proposed.motionVectorsJittered=e.motionJittered;proposed.reset=e.reset;
    proposed.orthographicProjection=sl::Boolean::eFalse;proposed.motionVectorsInvalidValue=e.motionInvalidValue;
    out=proposed;return A::ready;
}
}
