#include "dunia_conversion.hpp"
#include <cmath>
#include <algorithm>
#include <cstring>
#include "render_geometry.hpp"
#include "../native-runtime/fc4_camera_fields.hpp"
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
bool deriveDuniaNativeCamera(const std::array<float,232>& words,CameraTransforms& camera,
    DuniaFrameEvidence& evidence,DuniaTemporalRaw& raw) noexcept {
    // Exact FC4 column-major layout, not the FC5 buffer or guessed FOV field.
    auto matrix=[&](unsigned offset){
        sl::float4x4 m{};for(unsigned i=0;i<4;++i)m[i]={words[offset/4+i],words[offset/4+4+i],words[offset/4+8+i],words[offset/4+12+i]};return m;
    };
    auto m=matrix(480),view=matrix(560),invView=matrix(416),invProj=matrix(352);
    auto current=matrix(704),previous=matrix(768);
    auto get=[](const sl::float4x4& a,unsigned i,unsigned j){auto r=a[i];return j==0?r.x:j==1?r.y:j==2?r.z:r.w;};
    for(const auto* a:{&m,&view,&invView,&invProj,&current,&previous})
        for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)if(!scalar(get(*a,i,j)))return false;
    const auto w=evidence.renderWidth,h=evidence.renderHeight;
    if(!compatibleModeGeometry(w,h,evidence.outputWidth,evidence.outputHeight,evidence.nativeResolution)||
       !fc4native::nativeCameraWordsCandidate(words.data(),w,h)||!rigidView(view)||!rigidView(invView))return false;
    const double sx=m[0].x,sy=m[1].y,A=m[2].z,B=m[3].z;
    if(sx<=0||sy<=0||A<=0||B<=0||m[2].w!=-1)return false;
    sl::float2 zero{};
    if(!measureProjectionJitter(m,m,w,h,zero))return false; // centered perspective only
    const double nearZ=B/(1+A),farZ=B/A;
    if(!std::isfinite(nearZ)||!std::isfinite(farZ)||nearZ<=0||farZ<=nearZ||
       !close(sy/sx,double(w)/h,1e-4))return false;
    sl::float4x4 inverse{};
    if(!invertMatrix(m,inverse))return false;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
        if(!close(get(inverse,i,j),get(invProj,i,j),1e-4*std::max(1.f,std::abs(get(inverse,i,j)))))return false;
    const sl::float3 pos{invView[3].x,invView[3].y,invView[3].z},
        prior{words[36],words[37],words[38]};
    if(!vector(pos)||!vector(prior)||!close(pos.x,words[32],1e-3)||!close(pos.y,words[33],1e-3)||!close(pos.z,words[34],1e-3))return false;
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
        if(!close(get(view,i,j),get(invView,j,i),1e-4))return false;
    // ViewRotProjection stores rotation without world translation. Extract
    // signed clip shifts using the W column; recover a rigid basis without
    // interpreting the declared _CameraDirection_FOVDeg as projection FOV.
    // The previous projection can differ during ADS/FOV transitions.
    // Recover its focal scales from the de-jittered column lengths, not
    // from the current projection. Keep reverse-Z planes unchanged in
    // this first supported path; do not infer a depth range transition.
    auto extract=[&](const sl::float4x4& vp,sl::float4x4& rotation,sl::float4x4& projection,sl::float2& jitter){
        if(!close(vp[3].x,m[3].x)||!close(vp[3].y,m[3].y)||
           !relative(vp[3].z,m[3].z)||!close(vp[3].w,m[3].w))return false;
        double norm=0,dx=0,dy=0;
        for(unsigned i=0;i<3;++i){auto q=vp[i];norm+=double(q.w)*q.w;dx+=double(q.x)*q.w;dy+=double(q.y)*q.w;}
        if(!close(norm,1,1e-4))return false;dx/=norm;dy/=norm;
        double nx=0,ny=0;
        for(unsigned i=0;i<3;++i){
            auto q=vp[i];if(!close(q.z,-A*q.w,std::abs(A)*1e-4))return false;
            const double x=q.x-dx*q.w,y=q.y-dy*q.w;nx+=x*x;ny+=y*y;
        }
        const double fx=std::sqrt(nx),fy=std::sqrt(ny);
        if(!std::isfinite(fx)||!std::isfinite(fy)||fx<=0||fy<=0||
           !close(fy/fx,double(w)/h,1e-4))return false;
        projection=m;projection[0].x=float(fx);projection[1].y=float(fy);
        sl::float2 zero{};
        if(!measureProjectionJitter(projection,projection,w,h,zero))return false;
        for(unsigned i=0;i<3;++i){auto q=vp[i];
            rotation[i]={float((q.x-dx*q.w)/fx),float((q.y-dy*q.w)/fy),-q.w,0};}
        rotation[3]={0,0,0,1};if(!rigidView(rotation))return false;
        jitter={float(dx*w*.5),float(-dy*h*.5)};
        return std::isfinite(jitter.x)&&std::isfinite(jitter.y)&&std::abs(jitter.x)<=.5f&&std::abs(jitter.y)<=.5f;
    };
    sl::float4x4 currentRot{},priorView{},currentProjection{},priorProjection{},raster{};sl::float2 jitter{},previousJitter{};
    if(!extract(current,currentRot,currentProjection,jitter)||!extract(previous,priorView,priorProjection,previousJitter)||
       !relative(currentProjection[0].x,sx)||!relative(currentProjection[1].y,sy)||
       !applyProjectionJitter(m,w,h,jitter,raster))return false;
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
        if(!close(get(currentRot,i,j),get(view,i,j),1e-4))return false;
    const auto r=priorView[0],u=priorView[1],f=priorView[2];
    priorView[3]={float(-dot(prior,{r.x,u.x,f.x})),float(-dot(prior,{r.y,u.y,f.y})),float(-dot(prior,{r.z,u.z,f.z})),1};
    CameraTransforms proposed{m,view,priorProjection,priorView};
    auto e=evidence;e.position=pos;
    e.right={view[0].x,view[1].x,view[2].x};e.up={view[0].y,view[1].y,view[2].y};e.forward={-view[0].z,-view[1].z,-view[2].z};
    e.nearPlane=float(nearZ);e.farPlane=float(farZ);e.verticalFov=float(2*std::atan(1/sy));e.aspect=float(double(w)/h);
    e.viewZ=ViewZDirection::negative;e.depthInverted=sl::Boolean::eTrue;e.rasterProjection=raster;
    e.cameraFrame=e.rasterProjectionFrame=e.frame;e.sceneUnits=SceneSizeUnits::pixels;e.sceneX=0;e.sceneY=1;
    if(!cameraContract(proposed,e))return false;
    auto t=raw;t.sceneSize={words[208],words[209],0,0};
    camera=proposed;evidence=e;raw=t;return true;
}
bool deriveDuniaLatewarpPair(const std::array<float,232>& rendered,const std::array<float,232>& target,
    uint32_t width,uint32_t height,CameraTransforms& out) noexcept {
    // Use the actual viewport as the mathematical domain for the existing
    // decoder. This does NOT attest that the game renders at native resolution.
    DuniaFrameEvidence e{};e.renderWidth=e.outputWidth=width;e.renderHeight=e.outputHeight=height;e.nativeResolution=true;
    auto lateEvidence=e;
    CameraTransforms a{},b{};DuniaTemporalRaw rawA{},rawB{};
    if(!deriveDuniaNativeCamera(rendered,a,e,rawA)||!deriveDuniaNativeCamera(target,b,lateEvidence,rawB))return false;
    // Do not guess remapping between different depth ranges or coordinate
    // conventions. The current adapter only describes the known RH reverse-Z.
    if(e.viewZ!=lateEvidence.viewZ||e.depthInverted!=lateEvidence.depthInverted||
       a.viewToClip[2].z!=b.viewToClip[2].z||a.viewToClip[3].z!=b.viewToClip[3].z)return false;
    CameraTransforms pair{b.viewToClip,b.worldToView,a.viewToClip,a.worldToView};
    sl::Constants checked{};
    if(!cameraMatrices(pair,checked))return false;
    out=pair;return true;
}
bool confirmDuniaNativeConvention(const DuniaTemporalRaw& raw,const CameraTransforms& camera,
    const DuniaFrameEvidence& e,DuniaConvention& out) noexcept {
    if(!e.frame||e.temporalFrame!=e.frame||e.cameraFrame!=e.frame||
       e.rasterProjectionFrame!=e.frame||!e.rasterProjectionVerified||!e.jitterAppliedVerified||
       !compatibleModeGeometry(e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight,e.nativeResolution)||
       (out.storage!=MatrixStorage::unknown&&out.storage!=MatrixStorage::columnMajor)||
       (out.jitterUnits!=JitterUnits::unknown&&out.jitterUnits!=JitterUnits::verifiedRaster)||
       (out.verified&&!out.unjitteredMatrix))return false;
    sl::float2 jitter{};
    if(!measureProjectionJitter(camera.viewToClip,e.rasterProjection,e.renderWidth,e.renderHeight,jitter))return false;
    auto normalized=raw;normalized.jitter={jitter.x,jitter.y,0,0};
    DuniaConvention candidate{};
    candidate.storage=MatrixStorage::columnMajor;candidate.jitterUnits=JitterUnits::pixels;
    candidate.verified=candidate.unjitteredMatrix=candidate.jitterYDown=candidate.jitterSignMatches=true;
    sl::Constants checked{};
    if(!convertDuniaTemporal(normalized,candidate,camera,e.renderWidth,e.renderHeight,checked))return false;
    candidate.jitterUnits=JitterUnits::verifiedRaster;out=candidate;return true;
}
namespace {
bool completeDuniaMotionContract(DuniaFrameEvidence& e,const DuniaConvention& c,
    bool objectMotionVerified,bool denseValid,bool cameraOnlyDiagnostic) noexcept {
    using B=sl::Boolean;
    if(e.cameraOnlyDiagnostic||(!cameraOnlyDiagnostic&&!objectMotionVerified)||!denseValid||
       !e.depthVerified||!e.cameraVerified||!e.sameFrameVerified||
       !e.frame||e.frame!=e.temporalFrame||e.frame!=e.cameraFrame||
       e.frame!=e.motionFrame||e.frame!=e.depthFrame||e.frame!=e.rasterProjectionFrame||
       !e.rasterProjectionVerified||!e.jitterAppliedVerified||
       !compatibleModeGeometry(e.renderWidth,e.renderHeight,e.outputWidth,e.outputHeight,e.nativeResolution)||
       !c.verified||!c.unjitteredMatrix||c.storage!=MatrixStorage::columnMajor||c.jitterUnits!=JitterUnits::verifiedRaster||
       e.depthInverted!=B::eTrue||e.motionUnits!=MotionUnits::normalized||
       (e.motionVerified&&(!e.previousMinusCurrent||!e.motionYDown))||
       (e.cameraMotionIncluded!=B::eInvalid&&e.cameraMotionIncluded!=B::eTrue)||
       (e.motionDilated!=B::eInvalid&&e.motionDilated!=B::eFalse)||
       (e.motionJittered!=B::eInvalid&&e.motionJittered!=B::eFalse)||
       e.motionInvalidValue!=sl::INVALID_FLOAT)return false;
    // motionVerified describes the prospective output texture's direction and
    // units. In camera-only mode it does NOT attest object motion; every
    // consumer must also honor cameraOnlyDiagnostic. The executor still has
    // to complete the actual GPU reconstruction before NGX evaluation.
    e.previousMinusCurrent=e.motionYDown=e.motionVerified=true;
    e.cameraMotionIncluded=B::eTrue;
    e.motionDilated=e.motionJittered=B::eFalse;
    e.cameraOnlyDiagnostic=cameraOnlyDiagnostic;
    return true;
}
}
bool completeDuniaReconstructedMotionContract(DuniaFrameEvidence& e,const DuniaConvention& c,
    bool objectMotionVerified,bool denseValid) noexcept {
    return completeDuniaMotionContract(e,c,objectMotionVerified,denseValid,false);
}
bool completeDuniaCameraOnlyDiagnosticMotionContract(DuniaFrameEvidence& e,const DuniaConvention& c,
    bool explicitDiagnosticOptIn,bool cameraReconstructionAvailable) noexcept {
    return explicitDiagnosticOptIn&&completeDuniaMotionContract(e,c,false,cameraReconstructionAvailable,true);
}
bool nativeCameraHistoryMatches(const CameraTransforms& lastPublished,const CameraTransforms& current) noexcept {
    auto match=[](const sl::float4x4& a,const sl::float4x4& b,bool pose) noexcept {
        for(unsigned i=0;i<4;++i){
            const auto r=a[i],s=b[i];
            const float x[]{r.x,r.y,r.z,r.w},y[]{s.x,s.y,s.z,s.w};
            for(unsigned j=0;j<4;++j){
                if(!scalar(x[j])||!scalar(y[j]))return false;
                const double tolerance=pose?(i==3&&j<3?1e-3:1e-4):
                    std::max(1e-7,1e-4*std::abs(double(x[j])));
                if(!close(x[j],y[j],tolerance))return false;
            }
        }
        return true;
    };
    return rigidView(lastPublished.worldToView)&&rigidView(current.previousWorldToView)&&
        match(lastPublished.worldToView,current.previousWorldToView,true)&&
        match(lastPublished.viewToClip,current.previousViewToClip,false);
}
sl::Boolean nativeDlaaHistoryReset(sl::Boolean requested,bool backendReset,
    bool consecutive,bool cameraMatches) noexcept {
    // Missing cut evidence is conservative: never invent continuity merely
    // because the cameras agree. A positive reset request always wins.
    return requested==sl::Boolean::eFalse&&!backendReset&&consecutive&&cameraMatches?
        sl::Boolean::eFalse:sl::Boolean::eTrue;
}
bool prepareDuniaRasterJitter(const std::array<float,232>& source,uint32_t w,uint32_t h,
    sl::float2 jitter,std::array<float,232>& out,sl::float4x4* raster) noexcept {
    DuniaFrameEvidence evidence{};evidence.nativeResolution=true;
    evidence.renderWidth=evidence.outputWidth=w;evidence.renderHeight=evidence.outputHeight=h;
    CameraTransforms camera{};DuniaTemporalRaw raw{};
    if(!deriveDuniaNativeCamera(source,camera,evidence,raw))return false;
    sl::float2 baseline{};
    if(!measureProjectionJitter(camera.viewToClip,evidence.rasterProjection,w,h,baseline)||
       std::abs(baseline.x)>.001f||std::abs(baseline.y)>.001f)return false;
    // Object branch subtracts the pixel offset from SV_Position before
    // multiplying reciprocal viewport extent. Require centered native
    // offsets and previous clip matrix, otherwise avoid double correction.
    if(!close(source[210],1./w,1e-7)||!close(source[211],1./h,1e-7)||
       !close(source[212],0,.001)||!close(source[213],0,.001))return false;
    double norm=0,x=0,y=0;
    for(unsigned i=0;i<3;++i){
        const double a=source[192+i],b=source[196+i],q=source[204+i];
        norm+=q*q;x+=a*q;y+=b*q;
    }
    if(!close(norm,1,1e-4)||std::abs(x/norm*w*.5)>.001||std::abs(y/norm*h*.5)>.001)return false;
    sl::float4x4 combined{},shifted{};
    for(unsigned i=0;i<4;++i)combined[i]={source[176+i],source[180+i],source[184+i],source[188+i]};
    sl::float2 actual{};
    if(!applyCombinedProjectionJitter(combined,w,h,jitter,shifted)||
       !measureCombinedProjectionJitter(combined,shifted,w,h,actual)||
       std::abs(actual.x-jitter.x)>.001f||std::abs(actual.y-jitter.y)>.001f)return false;
    auto proposed=source;
    for(unsigned i=0;i<4;++i){proposed[176+i]=shifted[i].x;proposed[180+i]=shifted[i].y;}
    proposed[212]+=jitter.x;proposed[213]+=jitter.y;
    // Re-decode exactly the bytes to be uploaded. Match the applied offset,
    // and leave proof flags for the actual draw/coverage owner.
    auto check=evidence;CameraTransforms decoded{};DuniaTemporalRaw unused{};sl::float2 measured{};
    if(!deriveDuniaNativeCamera(proposed,decoded,check,unused)||
       !measureProjectionJitter(decoded.viewToClip,check.rasterProjection,w,h,measured)||
       std::abs(measured.x-(baseline.x+jitter.x))>.001f||
       std::abs(measured.y-(baseline.y+jitter.y))>.001f)return false;
    // The SDK consumes the absolute raster offset, while object motion
    // subtracts the patched pixel offset. Neither may disagree with the
    // decoded raster by more than the existing numerical tolerance.
    if(std::abs(measured.x-jitter.x)>.001f||std::abs(measured.y-jitter.y)>.001f||
       std::abs(measured.x-proposed[212])>.001f||std::abs(measured.y-proposed[213])>.001f)return false;
    out=proposed;
    if(raster)*raster=check.rasterProjection;
    return true;
}
bool prepareDuniaMaterialPixelOffsets(const std::array<float,232>& rasterSource,
    const std::array<float,232>& pixelSource,uint32_t w,uint32_t h,
    sl::float2 jitter,std::array<float,232>& out) noexcept {
    if(!w||!h||!scalar(jitter.x)||!scalar(jitter.y)||
       std::abs(jitter.x)>.5f||std::abs(jitter.y)>.5f||
       pixelSource[208]!=float(w)||pixelSource[209]!=float(h)||
       !close(pixelSource[210],1./w,1e-7)||!close(pixelSource[211],1./h,1e-7)||
       !close(pixelSource[212],0,.001)||!close(pixelSource[213],0,.001))return false;
    // The raster source is still independently validated by the full
    // projection path before submission. Require the same native offset
    // baseline, not merely two individually small offsets.
    for(unsigned k=208;k<214;++k)
        if(!scalar(pixelSource[k])||pixelSource[k]!=rasterSource[k])return false;
    auto proposed=pixelSource;
    proposed[212]+=jitter.x;proposed[213]+=jitter.y;
    out=proposed;return true;
}
bool DuniaRasterJitterCache::prepare(const std::array<float,232>& source,uint32_t w,uint32_t h,
    sl::float2 jitter,std::array<float,232>& out,bool* reused) noexcept {
    if(reused)*reused=false;
    for(const auto& entry:entries_){
        if(entry.valid&&entry.width==w&&entry.height==h&&
           !std::memcmp(&entry.jitter.x,&jitter.x,sizeof(float))&&
           !std::memcmp(&entry.jitter.y,&jitter.y,sizeof(float))&&
           !std::memcmp(entry.source.data(),source.data(),sizeof(source))){
            out=entry.patched;
            if(reused)*reused=true;
            return true;
        }
    }
    std::array<float,232> patched{};
    if(!prepareDuniaRasterJitter(source,w,h,jitter,patched))return false;
    // Populate before writing out (source and out may alias).
    auto& entry=entries_[next_];next_=(next_+1)%unsigned(entries_.size());
    entry.source=source;entry.patched=patched;entry.width=w;entry.height=h;
    entry.jitter=jitter;entry.valid=true;out=patched;
    return true;
}
bool matchesDuniaCenteredCamera(const std::array<float,232>& words,const std::array<float,16>& motion,uint32_t w,uint32_t h) noexcept {
    std::array<float,232> centered{};
    if(!prepareDuniaRasterJitter(words,w,h,{0,0},centered))return false;
    DuniaFrameEvidence evidence{};evidence.nativeResolution=true;
    evidence.renderWidth=evidence.outputWidth=w;evidence.renderHeight=evidence.outputHeight=h;
    CameraTransforms camera{};DuniaTemporalRaw raw{};raw.currentToPrev=motion;
    if(!deriveDuniaNativeCamera(words,camera,evidence,raw))return false;
    DuniaConvention c{};c.storage=MatrixStorage::columnMajor;c.jitterUnits=JitterUnits::pixels;
    c.verified=c.unjitteredMatrix=c.jitterYDown=c.jitterSignMatches=true;
    sl::Constants constants{};
    return convertDuniaTemporal(raw,c,camera,w,h,constants);
}
bool equivalentDiagnosticTemporalCamera(const std::array<float,232>& a,const std::array<float,232>& b,
    const std::array<float,16>& motion,uint32_t w,uint32_t h) noexcept {
    // The uploaded inverse projection is a redundant consistency check.
    // Normalize only these words for exact authoritative-field equality.
    auto normalized=b;
    for(unsigned i=88;i<104;++i)normalized[i]=a[i];
    return fc4native::nativeCameraDecoderWordsAgree(a.data(),normalized.data())&&
        matchesDuniaCenteredCamera(a,motion,w,h)&&matchesDuniaCenteredCamera(b,motion,w,h);
}
bool DuniaProjectionWitness::matches(uint64_t i,const std::array<float,232>& a) const noexcept {
    if(!i||i!=interval_)return false;
    // Precise inputs to the native camera decoder and projection patch,
    // not unrelated material constants.
    auto equal=[&](unsigned first,unsigned end) noexcept {
        for(unsigned k=first;k<end;++k)
            if(!scalar(a[k])||a[k]!=original_[k])return false;
        return true;
    };
    return equal(32,35)&&equal(36,39)&&equal(88,136)&&equal(140,156)&&equal(176,214);
}
bool DuniaProjectionWitness::matchesRasterCamera(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h) const noexcept {
    if(!i||i!=interval_||!w||!h||a[208]!=float(w)||a[209]!=float(h))return false;
    if(matches(i,a))return true;
    // Inverse projection (88..103) is a redundant consistency check,
    // not an output of deriveDuniaNativeCamera or a patched field.
    // All authoritative current/previous camera and viewport words
    // remain exact, including native offsets. No general float tolerance.
    auto normalized=a;
    for(unsigned k=88;k<104;++k)normalized[k]=original_[k];
    if(!matches(i,normalized))return false;
    DuniaFrameEvidence evidence{};evidence.nativeResolution=true;
    evidence.renderWidth=evidence.outputWidth=w;evidence.renderHeight=evidence.outputHeight=h;
    CameraTransforms camera{};DuniaTemporalRaw raw{};
    // Validate BOTH independently; a witness recorded by a controlled
    // caller cannot confer validity on a malformed inverse matrix.
    return deriveDuniaNativeCamera(original_,camera,evidence,raw)&&
           deriveDuniaNativeCamera(a,camera,evidence,raw);
}
bool DuniaProjectionWitness::matchesCurrentRaster(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h) const noexcept {
    if(!i||i!=interval_||!w||!h||a[208]!=float(w)||a[209]!=float(h))return false;
    if(matches(i,a))return true;
    // Previous origin and previous rotation/projection do not determine
    // current raster placement. The independently decoded focal scales
    // in the standalone projection may have rounding differences, but
    // ONLY with identical authoritative current combined raster matrix,
    // exact depth coefficients, view, origin and viewport. Both complete
    // decoders below must still validate against that exact raster.
    // Temporal consumers retain their own strict standalone projection.
    auto normalized=a;
    for(unsigned k=36;k<39;++k)normalized[k]=original_[k];
    for(unsigned k=88;k<104;++k)normalized[k]=original_[k];
    normalized[120]=original_[120];normalized[125]=original_[125];
    for(unsigned k=192;k<208;++k)normalized[k]=original_[k];
    if(!matches(i,normalized))return false;
    DuniaFrameEvidence e{};e.nativeResolution=true;
    e.renderWidth=e.outputWidth=w;e.renderHeight=e.outputHeight=h;
    CameraTransforms c{};DuniaTemporalRaw raw{};
    return deriveDuniaNativeCamera(original_,c,e,raw)&&deriveDuniaNativeCamera(a,c,e,raw);
}
bool DuniaProjectionWitness::matchesTemporal(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h) const noexcept {
    if(!i||i!=temporalInterval_)return false;
    DuniaProjectionWitness reference;
    reference.record(i,temporal_);
    return reference.matchesRasterCamera(i,a,w,h);
}
const char* DuniaProjectionWitness::drawRefusal(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h,bool temporalConsumer) const noexcept {
    if(!i||i<interval_||i<temporalInterval_)return "frame_camera_interval";
    auto differs=[&](const std::array<float,232>& reference,unsigned first,unsigned end) noexcept {
        for(unsigned k=first;k<end;++k)
            if(!scalar(a[k])||a[k]!=reference[k])return true;
        return false;
    };
    if(i==interval_&&!matchesCurrentRaster(i,a,w,h)){
        if(!w||!h||a[208]!=float(w)||a[209]!=float(h)||differs(original_,208,214))
            return "frame_camera_viewport";
        if(differs(original_,32,35))return "frame_camera_origin";
        if(differs(original_,104,120)||differs(original_,140,156))return "frame_camera_view";
        // Report the authoritative combined raster mismatch first.
        // Standalone focal rounding alone is potentially redundant;
        // changed combined coefficients are not. No admission change.
        if(differs(original_,176,192))return "frame_camera_current_vp";
        if(differs(original_,120,136))return "frame_camera_projection";
        // Remaining mismatch is an independently decoded redundant
        // inverse or a malformed previous camera, not permission to
        // relax numeric validation.
        return "frame_camera_decode";
    }
    if(temporalConsumer&&i==temporalInterval_&&!matchesTemporal(i,a,w,h)){
        if(differs(temporal_,36,39))return "frame_camera_prior_origin";
        if(differs(temporal_,192,208))return "frame_camera_prior_vp";
        return "frame_camera_temporal";
    }
    return nullptr;
}
DuniaProjectionMismatch DuniaProjectionWitness::describeMismatch(uint64_t i,const std::array<float,232>& a,
    bool temporalConsumer) const noexcept {
    if(!i||i!=interval_)return {};
    const auto& previous=temporalConsumer&&i==temporalInterval_?temporal_:original_;
    const auto mask=[&](const std::array<float,232>& reference,unsigned first,unsigned count) noexcept {
        uint32_t bits=0;
        for(unsigned k=0;k<count;++k)if(!scalar(a[first+k])||a[first+k]!=reference[first+k])bits|=uint32_t(1)<<k;
        return bits;
    };
    return {true,temporalConsumer,mask(original_,120,16),mask(original_,88,16),
        mask(original_,176,16),mask(previous,192,16),mask(original_,208,6),
        mask(original_,32,3),mask(previous,36,3),mask(original_,140,16),mask(original_,104,16)};
}
bool DuniaProjectionWitness::captureCurrentPair(uint64_t i,const std::array<float,232>& a,DuniaCameraPair& out) const noexcept {
    if(!i||i!=interval_)return false;
    static_assert(sizeof(float)==sizeof(uint32_t),"camera word width");
    DuniaCameraPair pair{};pair.interval=i;
    unsigned k=0;
    for(const auto& group:duniaCameraWordGroups){
        for(unsigned j=0;j<group.count;++j,++k){
            std::memcpy(&pair.reference[k],&original_[group.offset+j],sizeof(uint32_t));
            std::memcpy(&pair.candidate[k],&a[group.offset+j],sizeof(uint32_t));
        }
    }
    out=pair;return true;
}
bool DuniaProjectionWitness::compatibleDraw(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h,bool temporalConsumer) const noexcept {
    return !drawRefusal(i,a,w,h,temporalConsumer);
}
void DuniaProjectionWitness::recordDraw(uint64_t i,const std::array<float,232>& a,bool temporalConsumer) noexcept {
    if(!i||i<interval_||i<temporalInterval_)return;
    record(i,a);
    if(temporalConsumer&&i>temporalInterval_){temporal_=a;temporalInterval_=i;}
}
bool DuniaProjectionWitness::readDiagnosticTemporalWitness(uint64_t i,
    const std::array<float,232>& observer,const std::array<float,16>& motion,
    uint32_t w,uint32_t h,std::array<float,232>& out) const noexcept {
    if(!i||i!=interval_||i!=temporalInterval_||
       !matchesDiagnosticCamera(i,observer,w,h)||
       !fc4native::nativeCameraShiftsAgree(observer.data(),temporal_.data(),w,h)||
       !matchesPublicationCamera(i,temporal_,w,h)||
       !matchesDiagnosticTemporalCandidate(i,temporal_,motion,w,h))return false;
    out=temporal_;return true;
}
bool DuniaProjectionWitness::matchesPublicationCamera(uint64_t i,const std::array<float,232>& a,
    uint32_t w,uint32_t h) const noexcept {
    return matchesCurrentRaster(i,a,w,h)&&matchesTemporal(i,a,w,h);
}
bool resolveNativeSceneExposure(bool linearNonPreExposedScene,const NativeSceneExposure& e,
    uint32_t frame,float& preExposure) noexcept {
    if(!frame)return false;
    if(linearNonPreExposedScene){
        if(e.frame||e.preExposure!=0.f||e.linearPreExposedVerified)return false;
        preExposure=1.f;return true;
    }
    if(!e.linearPreExposedVerified||e.frame!=frame||!scalar(e.preExposure)||e.preExposure<=0.f)return false;
    preExposure=e.preExposure;return true;
}
TemporalAssembly assembleDuniaFrameConstants(const DuniaTemporalRaw& raw,const DuniaConvention& c,const CameraTransforms& camera,
    const DuniaFrameEvidence& e,sl::Constants& out,bool allowCameraOnlyDiagnostic) noexcept {
    using A=TemporalAssembly;
    if(e.cameraOnlyDiagnostic!=allowCameraOnlyDiagnostic||!c.verified||!e.sceneVerified||!e.cameraVerified||!e.depthVerified||!e.motionVerified||!e.sameFrameVerified||!e.rasterProjectionVerified)return A::missingEvidence;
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
