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
bool close(double actual,double expected,double tolerance=1e-5) noexcept {
    return std::isfinite(actual)&&std::isfinite(expected)&&std::abs(actual-expected)<=tolerance;
}
bool relative(double actual,double expected) noexcept {
    return close(actual,expected,std::abs(expected)*1e-5);
}
bool rigidView(const sl::float4x4& m) noexcept {
    const auto a=m[0],b=m[1],c=m[2],d=m[3];
    sl::float3 right{a.x,b.x,c.x},up{a.y,b.y,c.y},forward{a.z,b.z,c.z};
    return unit(right)&&unit(up)&&unit(forward)&&
        std::abs(dot(right,up))<=1e-4&&std::abs(dot(right,forward))<=1e-4&&std::abs(dot(up,forward))<=1e-4&&
        close(a.w,0)&&close(b.w,0)&&close(c.w,0)&&close(d.w,1)&&scalar(d.x)&&scalar(d.y)&&scalar(d.z)&&
        close(double(right.y*up.z-right.z*up.y)*forward.x+
              double(right.z*up.x-right.x*up.z)*forward.y+
              double(right.x*up.y-right.y*up.x)*forward.z,1,1e-3);
}
bool cameraContract(const CameraTransforms& camera,const DuniaFrameEvidence& e) noexcept {
    const auto& v=camera.worldToView;
    if(!rigidView(v)||!rigidView(camera.previousWorldToView))return false;
    if(e.viewZ!=ViewZDirection::positive&&e.viewZ!=ViewZDirection::negative)return false;
    const double sign=e.viewZ==ViewZDirection::positive?1.:-1.;
    const auto r=v[0],u=v[1],f=v[2],t=v[3];
    if(!close(r.x,e.right.x)||!close(u.x,e.right.y)||!close(f.x,e.right.z)||
       !close(r.y,e.up.x)||!close(u.y,e.up.y)||!close(f.y,e.up.z)||
       !close(r.z,sign*e.forward.x)||!close(u.z,sign*e.forward.y)||!close(f.z,sign*e.forward.z)||
       !close(t.x,-dot(e.position,e.right),1e-3)||!close(t.y,-dot(e.position,e.up),1e-3)||
       !close(t.z,-sign*dot(e.position,e.forward),1e-3))return false;
    const auto& m=camera.viewToClip;
    const double n=e.nearPlane,far=e.farPlane;
    const double sy=1/std::tan(double(e.verticalFov)/2),sx=sy/e.aspect;
    const bool reverse=e.depthInverted==sl::Boolean::eTrue;
    const double A=reverse?-n/(far-n):far/(far-n),B=reverse?n*far/(far-n):-n*far/(far-n);
    return relative(m[0].x,sx)&&relative(m[1].y,sy)&&relative(m[2].z,sign*A)&&relative(m[3].z,B)&&
        close(m[0].y,0)&&close(m[0].z,0)&&close(m[0].w,0)&&
        close(m[1].x,0)&&close(m[1].z,0)&&close(m[1].w,0)&&
        close(m[2].x,0)&&close(m[2].y,0)&&close(m[2].w,sign)&&close(camera.previousViewToClip[2].w,sign)&&
        close(m[3].x,0)&&close(m[3].y,0)&&close(m[3].w,0);
}
bool rasterJitterMatches(const sl::float4x4& baseline,const sl::float4x4& raster,
    uint32_t w,uint32_t h,sl::float2 jitter,ViewZDirection direction) noexcept {
    const double sign=direction==ViewZDirection::negative?-1.:1.;
    // For clip.w = +/- view Z, a signed shift to row 2 X/Y shifts NDC
    // by a constant. D3D screen Y is down. Compare all other entries
    // as well, so an altered FOV or depth projection is not jitter.
    for(unsigned i=0;i<4;++i){
        auto a=baseline[i],b=raster[i];
        if(i==2){
            if(!close(sign*(double(b.x)-a.x)*w*.5,jitter.x,1e-3)||
               !close(sign*(double(a.y)-b.y)*h*.5,jitter.y,1e-3))return false;
        }else if(!close(a.x,b.x)||!close(a.y,b.y))return false;
        if(!close(a.z,b.z,1e-7)||!close(a.w,b.w,1e-7))return false;
    }
    return true;
}
bool sceneComponent(float value,uint32_t extent,SceneSizeUnits units) noexcept {
    if(!scalar(value)||value<=0)return false;
    double expected=units==SceneSizeUnits::pixels?double(extent):1./extent;
    return std::abs(double(value)-expected)<=expected*1e-5;
}
}
TemporalAssembly assembleDuniaFrameConstants(const DuniaTemporalRaw& raw,const DuniaConvention& c,const CameraTransforms& camera,
    const DuniaFrameEvidence& e,sl::Constants& out) noexcept {
    using A=TemporalAssembly;
    if(!c.verified||!e.sceneVerified||!e.cameraVerified||!e.depthVerified||!e.motionVerified||!e.sameFrameVerified||!e.rasterProjectionVerified)return A::missingEvidence;
    if(e.frame!=e.temporalFrame||e.frame!=e.cameraFrame||e.frame!=e.colorFrame||e.frame!=e.depthFrame||e.frame!=e.motionFrame||e.frame!=e.rasterProjectionFrame)return A::frameMismatch;
    if(!compatibleModeGeometry(e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight,e.nativeResolution)||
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
    if(!cameraContract(camera,e))return A::invalidCamera;
    sl::Constants proposed{};
    if(!motionScale(e.motionUnits,e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight,e.previousMinusCurrent,e.motionYDown,proposed.mvecScale))return A::invalidMotionDepth;
    // FC4's observed mask shader does not use its jitter words. Allow an
    // independent, verified actual raster projection to provide the offset,
    // without pretending the unused constant bytes contain jitter.
    if(c.jitterUnits==JitterUnits::verifiedRaster){
        if(!e.jitterAppliedVerified)return A::missingEvidence;
        sl::float2 measured{};
        if(!measureProjectionJitter(camera.viewToClip,e.rasterProjection,e.renderWidth,e.renderHeight,measured))return A::invalidTemporal;
        DuniaTemporalRaw normalized=raw;
        normalized.jitter={measured.x,measured.y,0,0};
        auto convention=c;convention.jitterUnits=JitterUnits::pixels;convention.jitterX=0;convention.jitterY=1;
        convention.jitterYDown=convention.jitterSignMatches=true;
        if(!convertDuniaTemporal(normalized,convention,camera,e.renderWidth,e.renderHeight,proposed))return A::invalidTemporal;
    }else if(!convertDuniaTemporal(raw,c,camera,e.renderWidth,e.renderHeight,proposed)||
       !rasterJitterMatches(camera.viewToClip,e.rasterProjection,e.renderWidth,e.renderHeight,proposed.jitterOffset,e.viewZ))return A::invalidTemporal;
    proposed.cameraPinholeOffset={0,0};
    proposed.cameraPos=e.position;proposed.cameraUp=e.up;proposed.cameraRight=e.right;proposed.cameraFwd=e.forward;
    proposed.cameraNear=e.nearPlane;proposed.cameraFar=e.farPlane;proposed.cameraFOV=e.verticalFov;proposed.cameraAspectRatio=e.aspect;
    proposed.depthInverted=e.depthInverted;proposed.cameraMotionIncluded=e.cameraMotionIncluded;proposed.motionVectors3D=sl::Boolean::eFalse;
    proposed.motionVectorsDilated=e.motionDilated;proposed.motionVectorsJittered=e.motionJittered;proposed.reset=e.reset;
    proposed.orthographicProjection=sl::Boolean::eFalse;proposed.motionVectorsInvalidValue=e.motionInvalidValue;
    out=proposed;return A::ready;
}
}
