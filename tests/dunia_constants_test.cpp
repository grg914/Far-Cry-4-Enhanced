#include <string_view>
#include "dunia_latewarp.hpp"
#include "../native-runtime/fc4_camera_fields.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
using namespace fc4;
int main(){
    assert(acceptsArchivedNativeTrial(archivedNativeTrialMask));
    assert(!acceptsArchivedNativeTrial(0));
    assert(!acceptsArchivedNativeTrial(archivedNativeTrialMask&~trialLinearUnscaledScene));
    assert(!acceptsArchivedNativeTrial(archivedNativeTrialMask&~trialDenseObjectMotion));
    assert(!acceptsArchivedNativeTrial(archivedNativeTrialMask|0x80000000u));
    // Explicit radiometry only: unscaled and pre-exposed linear contracts
    // are distinct; no implicit unit fallback for unknown input.
    float exposure=7.f;
    NativeSceneExposure radiometry{};
    assert(!resolveNativeSceneExposure(false,radiometry,17,exposure)&&exposure==7.f);
    assert(resolveNativeSceneExposure(true,radiometry,17,exposure)&&exposure==1.f);
    radiometry={17,.25f,true};
    assert(resolveNativeSceneExposure(false,radiometry,17,exposure)&&exposure==.25f);
    radiometry={18,4.f,true};
    assert(resolveNativeSceneExposure(false,radiometry,18,exposure)&&exposure==4.f);
    assert(!resolveNativeSceneExposure(false,radiometry,17,exposure)&&exposure==4.f);
    assert(!resolveNativeSceneExposure(true,radiometry,18,exposure)&&exposure==4.f);
    radiometry.linearPreExposedVerified=false;
    assert(!resolveNativeSceneExposure(false,radiometry,18,exposure)&&exposure==4.f);
    radiometry.linearPreExposedVerified=true;
    for(float badExposure:{0.f,-1.f,sl::INVALID_FLOAT,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        radiometry.preExposure=badExposure;
        assert(!resolveNativeSceneExposure(false,radiometry,18,exposure)&&exposure==4.f);
    }
    assert(!resolveNativeSceneExposure(true,{},0,exposure)&&exposure==4.f);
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

    // Explicit synthetic evidence: never claim these are the real engine's conventions.
    camera={id,id,id,id};raw.currentToPrev[3]=0;
    c.storage=MatrixStorage::rowMajor;c.jitterUnits=JitterUnits::pixels;c.jitterYDown=true;
    raw.jitter[0]=.25f;raw.jitter[1]=-.125f;
    DuniaFrameEvidence e{};e.renderWidth=64;e.renderHeight=36;e.outputWidth=96;e.outputHeight=54;
    e.sceneUnits=SceneSizeUnits::pixels;e.motionUnits=MotionUnits::render_pixels;
    e.position={0,0,0};e.up={0,1,0};e.right={1,0,0};e.forward={0,0,1};
    e.nearPlane=.1f;e.farPlane=1000;e.verticalFov=1;e.aspect=16.f/9;
    e.depthInverted=e.motionDilated=e.motionJittered=sl::Boolean::eFalse;
    e.cameraMotionIncluded=e.reset=sl::Boolean::eTrue;e.previousMinusCurrent=e.motionYDown=true;
    e.frame=e.temporalFrame=e.cameraFrame=e.colorFrame=e.depthFrame=e.motionFrame=e.rasterProjectionFrame=17;
    // Realistic synthetic perspective, not the identity fixture used for
    // the lower-level reprojection unit tests above.
    const float sy=1.f/std::tan(e.verticalFov/2),sx=sy/e.aspect;
    const float Acoef=e.farPlane/(e.farPlane-e.nearPlane);
    sl::float4x4 projection{};
    projection[0]={sx,0,0,0};projection[1]={0,sy,0,0};
    projection[2]={0,0,Acoef,1};projection[3]={0,0,-e.nearPlane*Acoef,0};
    camera={projection,id,projection,id};
    e.rasterProjection=projection;e.rasterProjection[2].x=2*.25f/64;e.rasterProjection[2].y=-2*(-.125f)/36;
    e.rasterProjectionVerified=true;
    using A=TemporalAssembly;
    out.jitterOffset={9,9};assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::missingEvidence&&out.jitterOffset.x==9);
    e.sceneVerified=e.cameraVerified=e.depthVerified=e.motionVerified=e.sameFrameVerified=true;
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::ready);
    assert(out.mvecScale.x==1.f/64&&out.mvecScale.y==1.f/36&&out.cameraNear==.1f&&out.reset==sl::Boolean::eTrue&&out.jitterOffset.x==.25f);
    auto bad=e;bad.rasterProjectionVerified=false;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::missingEvidence);
    bad=e;bad.rasterProjectionFrame=16;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::frameMismatch);
    bad=e;bad.rasterProjection[2].x=0;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidTemporal);
    bad=e;bad.rasterProjection[0].x*=1.01f;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidTemporal);
    bad=e;bad.position.x=1;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    bad=e;bad.verticalFov=.8f;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    bad=e;bad.depthInverted=sl::Boolean::eTrue;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    auto wrongCamera=camera;wrongCamera.viewToClip=id;assert(assembleDuniaFrameConstants(raw,c,wrongCamera,e,out)==A::invalidCamera);
    // Valid camera translated in world space with the matching view transform.
    auto translated=camera;translated.worldToView[3].x=-2;translated.previousWorldToView=translated.worldToView;
    bad=e;bad.position.x=2;assert(assembleDuniaFrameConstants(raw,c,translated,bad,out)==A::ready);
    bad=e;bad.depthFrame=16;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::frameMismatch);
    bad=e;bad.outputWidth=100;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::geometryMismatch);
    bad=e;bad.forward=bad.up;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    bad=e;bad.cameraMotionIncluded=sl::Boolean::eFalse;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidMotionDepth);
    bad=e;bad.motionUnits=static_cast<MotionUnits>(99);assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidMotionDepth);
    raw.sceneSize[0]=65;assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::geometryMismatch);raw.sceneSize[0]=64;
    raw.jitter[0]=.6f;assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::invalidTemporal&&out.jitterOffset.x==.25f);raw.jitter[0]=.25f;
    c.storage=static_cast<MatrixStorage>(99);assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::invalidTemporal);c.storage=MatrixStorage::rowMajor;
    e.sceneUnits=SceneSizeUnits::reciprocalPixels;raw.sceneSize[0]=1.f/64;raw.sceneSize[1]=1.f/36;
    e.motionUnits=MotionUnits::ndc;e.motionYDown=false;e.previousMinusCurrent=false;
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::ready&&out.mvecScale.x==-.5f&&out.mvecScale.y==.5f);
    // FC4-style RH reverse-Z. Explicit convention, not automatic activation.
    e.viewZ=ViewZDirection::negative;e.forward={0,0,-1};e.depthInverted=sl::Boolean::eTrue;
    e.nearPlane=.1f;e.farPlane=8000.f;e.verticalFov=2.f*std::atan(1.f/2.790552f);
    const float rhsY=1.f/std::tan(e.verticalFov/2),rhsX=rhsY/e.aspect;
    sl::float4x4 rh{};rh[0]={rhsX,0,0,0};rh[1]={0,rhsY,0,0};
    rh[2]={0,0,e.nearPlane/(e.farPlane-e.nearPlane),-1};rh[3]={0,0,e.nearPlane*e.farPlane/(e.farPlane-e.nearPlane),0};
    camera={rh,id,rh,id};e.rasterProjection=rh;
    e.rasterProjection[2].x=-2*.25f/64;e.rasterProjection[2].y=2*(-.125f)/36;
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::ready);
    assert(out.cameraFwd.z==-1&&out.depthInverted==sl::Boolean::eTrue&&out.cameraViewToClip[2].w==-1);
    bad=e;bad.viewZ=ViewZDirection::positive;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    bad=e;bad.forward={0,0,1};assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidCamera);
    bad=e;bad.rasterProjection[2].x*=-1;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidTemporal);
    // A translated RH camera must preserve physical forward and position.
    auto rhTranslated=camera;rhTranslated.worldToView[3].z=-3;rhTranslated.previousWorldToView=rhTranslated.worldToView;
    bad=e;bad.position.z=3;assert(assembleDuniaFrameConstants(raw,c,rhTranslated,bad,out)==A::ready);
    // Native geometry is explicit, still requires all same-frame/raster proof.
    e.outputWidth=64;e.outputHeight=36;
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::geometryMismatch);
    e.nativeResolution=true;assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::ready);
    bad=e;bad.outputWidth=96;bad.outputHeight=54;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::geometryMismatch);
    bad=e;bad.rasterProjectionVerified=false;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::missingEvidence);
    c.jitterUnits=JitterUnits::verifiedRaster;
    raw.jitter.fill(std::numeric_limits<float>::quiet_NaN());
    assert(!convertDuniaTemporal(raw,c,camera,e.renderWidth,e.renderHeight,out));
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::missingEvidence);
    e.jitterAppliedVerified=true;
    assert(applyProjectionJitter(camera.viewToClip,64,36,{-.375f,.25f},e.rasterProjection));
    assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::ready);
    assert(std::abs(out.jitterOffset.x+.375f)<1e-6f&&std::abs(out.jitterOffset.y-.25f)<1e-6f);
    bad=e;bad.rasterProjection[3].z*=2;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::invalidTemporal);
    bad=e;bad.rasterProjectionFrame--;assert(assembleDuniaFrameConstants(raw,c,camera,bad,out)==A::frameMismatch);
    raw.currentToPrev[0]=2;assert(assembleDuniaFrameConstants(raw,c,camera,e,out)==A::invalidTemporal);
    assert(std::abs(out.jitterOffset.x+.375f)<1e-6f);
    // Synthetic exact native buffer: current identity pose, prior translated
    // pose, centered RH reverse-Z projection and a real combined jitter shift.
    std::array<float,232> cameraWords{};
    auto put=[&](unsigned offset,const sl::float4x4& a){
        for(unsigned i=0;i<4;++i){auto q=a[i];
            cameraWords[offset/4+i]=q.x;cameraWords[offset/4+4+i]=q.y;
            cameraWords[offset/4+8+i]=q.z;cameraWords[offset/4+12+i]=q.w;}
    };
    sl::float4x4 ip{},rp{};assert(invertMatrix(rh,ip));
    assert(applyProjectionJitter(rh,64,36,{-.375f,.25f},rp));
    put(352,ip);put(416,id);put(480,rh);put(560,id);put(704,rp);put(768,rh);
    cameraWords[36]=2.f;cameraWords[208]=64;cameraWords[209]=36;
    auto liveEvidence=e;liveEvidence.motionUnits=MotionUnits::normalized;
    liveEvidence.previousMinusCurrent=liveEvidence.motionYDown=true;
    CameraTransforms liveCamera{};DuniaTemporalRaw liveRaw{};
    auto expected=CameraTransforms{rh,id,rh,id};expected.previousWorldToView[3].x=-2;
    sl::Constants reference{};assert(cameraMatrices(expected,reference));
    for(unsigned i=0;i<4;++i){auto q=reference.clipToPrevClip[i];
        liveRaw.currentToPrev[i]=q.x;liveRaw.currentToPrev[4+i]=q.y;
        liveRaw.currentToPrev[8+i]=q.z;liveRaw.currentToPrev[12+i]=q.w;}
    c.storage=MatrixStorage::columnMajor;
    assert(deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    assert(liveCamera.previousWorldToView[3].x==-2&&liveEvidence.nearPlane>0);
    assert(assembleDuniaFrameConstants(liveRaw,c,liveCamera,liveEvidence,out)==A::ready);
    assert(out.mvecScale.x==1&&out.mvecScale.y==1&&std::abs(out.jitterOffset.x+.375f)<1e-6f);
    // Reuse the exact existing Dunia fixture, including inverse projection,
    // previous-origin validation and nonzero raster jitter. The new pair
    // uses the two current transforms, NOT the engine's prior-frame pose.
    {
        const auto rendered=cameraWords;
        auto target=rendered;
        target[32]=3.f;target[107]=3.f;target[143]=-3.f;
        CameraTransforms pair{};
        assert(deriveDuniaLatewarpPair(rendered,target,64,36,pair));
        assert(pair.previousWorldToView[3].x==0&&pair.worldToView[3].x==-3);
        assert(pair.viewToClip[2].w==-1&&pair.previousViewToClip[2].w==-1);
        assert(pair.viewToClip[2].x==0&&pair.viewToClip[2].y==0);
        fc4direct::QualifiedWarpMatrices matrices{};
        assert(packDuniaLatewarp(rendered,target,64,36,matrices));
        assert(matrices.targetView[12]==-3 && matrices.renderedView[12]==0 &&
               matrices.targetView[3]==0 && matrices.targetProjection[11]==-1 &&
               matrices.targetProjection[8]==0 && matrices.targetProjection[9]==0 &&
               matrices.renderedProjection==matrices.targetProjection);
        auto invalid=target;invalid[107]=4.f;
        assert(!packDuniaLatewarp(rendered,invalid,64,36,matrices)&&matrices.targetView[12]==-3);
        assert(!deriveDuniaLatewarpPair(rendered,invalid,64,36,pair)&&pair.worldToView[3].x==-3);
        invalid=target;invalid[208]=65;
        assert(!deriveDuniaLatewarpPair(rendered,invalid,64,36,pair));
        assert(deriveDuniaLatewarpPair(rendered,rendered,64,36,pair)&&pair.worldToView[3].x==0);
    }
    // Private viewport candidate selection: the native motion matrix
    // distinguishes equal-jitter cameras with different previous poses.
    {
        auto centered=cameraWords;
        for(unsigned i=0;i<16;++i){
            const auto row=rh[i%4];
            const float v[]{row.x,row.y,row.z,row.w};
            centered[176+i]=v[i/4];
        }
        centered[210]=1.f/64;centered[211]=1.f/36;
        assert(matchesDuniaCenteredCamera(centered,liveRaw.currentToPrev,64,36));
        auto wrong=centered;wrong[36]=3.f;
        assert(!matchesDuniaCenteredCamera(wrong,liveRaw.currentToPrev,64,36));
        wrong=centered;wrong[212]=.25f;
        assert(!matchesDuniaCenteredCamera(wrong,liveRaw.currentToPrev,64,36));
        assert(!matchesDuniaCenteredCamera(cameraWords,liveRaw.currentToPrev,64,36));
        // Identity reprojection cannot select a unique FOV by itself.
        // Independently valid different focal scales must not enter the
        // diagnostic ambiguity comparison against the accepted raster.
        auto stationary=centered;
        for(unsigned i=0;i<3;++i)stationary[36+i]=stationary[32+i];
        for(unsigned i=0;i<16;++i)stationary[192+i]=stationary[176+i];
        auto other=stationary;
        auto alternate=rh;alternate[0].x*=.4256767f;alternate[1].y*=.4256767f;
        sl::float4x4 inverseAlternate{};assert(invertMatrix(alternate,inverseAlternate));
        const auto write=[&](unsigned base,const sl::float4x4& m){
            for(unsigned i=0;i<16;++i){const auto row=m[i%4];const float v[]{row.x,row.y,row.z,row.w};other[base+i]=v[i/4];}
        };
        write(88,inverseAlternate);write(120,alternate);write(176,alternate);write(192,alternate);
        std::array<float,16> identityMotion{};identityMotion[0]=identityMotion[5]=identityMotion[10]=identityMotion[15]=1.f;
        assert(matchesDuniaCenteredCamera(stationary,identityMotion,64,36));
        assert(matchesDuniaCenteredCamera(other,identityMotion,64,36));
        DuniaProjectionWitness selectedRaster;
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,stationary,identityMotion,64,36));
        selectedRaster.recordDraw(1,stationary,false);
        assert(selectedRaster.matchesDiagnosticTemporalCandidate(1,stationary,identityMotion,64,36));
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,other,identityMotion,64,36));
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(2,stationary,identityMotion,64,36));
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,stationary,identityMotion,65,36));
        auto wrongMotion=identityMotion;wrongMotion[12]=.25f;
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,stationary,wrongMotion,64,36));
        auto inverseRounded=stationary;inverseRounded[88]+=1e-6f;
        assert(inverseRounded[88]!=stationary[88]);
        assert(selectedRaster.matchesDiagnosticTemporalCandidate(1,inverseRounded,identityMotion,64,36));
        assert(equivalentDiagnosticTemporalCamera(stationary,inverseRounded,identityMotion,64,36));
        auto badInverse=stationary;badInverse[88]+=0.1f;
        assert(!equivalentDiagnosticTemporalCamera(stationary,badInverse,identityMotion,64,36));
        assert(!equivalentDiagnosticTemporalCamera(stationary,other,identityMotion,64,36));
        assert(!equivalentDiagnosticTemporalCamera(stationary,inverseRounded,wrongMotion,64,36));
        unsigned refusalMask=0;
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,other,identityMotion,64,36,&refusalMask)&&refusalMask==1u);
        assert(!selectedRaster.matchesDiagnosticTemporalCandidate(1,stationary,wrongMotion,64,36,&refusalMask)&&refusalMask==2u);
        // Same current raster, different previous pose; the retained
        // temporal consumer is independently matched to native motion.
        auto firstRaster=centered;firstRaster[36]=3.f;
        DuniaProjectionWitness split;
        split.recordDraw(7,firstRaster,false);
        std::array<float,232> recovered{};recovered.fill(-7.f);
        const auto untouched=recovered;
        assert(!split.readDiagnosticTemporalWitness(7,firstRaster,liveRaw.currentToPrev,64,36,recovered)&&recovered==untouched);
        assert(split.compatibleDraw(7,centered,64,36,true));
        split.recordDraw(7,centered,true);
        assert(!split.matchesDiagnosticTemporalCandidate(7,firstRaster,liveRaw.currentToPrev,64,36,&refusalMask)&&refusalMask==2u);
        assert(split.readDiagnosticTemporalWitness(7,firstRaster,liveRaw.currentToPrev,64,36,recovered)&&recovered==centered);
        recovered=untouched;
        assert(!split.readDiagnosticTemporalWitness(8,firstRaster,liveRaw.currentToPrev,64,36,recovered)&&recovered==untouched);
        assert(!split.readDiagnosticTemporalWitness(7,firstRaster,identityMotion,64,36,recovered)&&recovered==untouched);
        assert(!split.readDiagnosticTemporalWitness(7,other,liveRaw.currentToPrev,64,36,recovered)&&recovered==untouched);
        assert(!split.readDiagnosticTemporalWitness(7,firstRaster,liveRaw.currentToPrev,65,36,recovered)&&recovered==untouched);
        auto shiftConflict=firstRaster;shiftConflict[192+8]+=0.01f;
        assert(!split.readDiagnosticTemporalWitness(7,shiftConflict,liveRaw.currentToPrev,64,36,recovered)&&recovered==untouched);
    }
    // Large absolute coordinates must cancel before projection. The engine
    // matrix is derived analytically from relative translation, independently
    // of cameraMatrices. The old absolute FP32 intermediates lose precision.
    {
        sl::float4x4 p{};
        p[0]={1.234567f,0,0,0};p[1]={0,2.34567f,0,0};
        p[2]={0,0,.0000125f,-1};p[3]={0,0,.10000125f,0};
        auto current=id,previous=id;
        current[3]={-10000.f,-5000.f,-1000.f,1};
        previous[3]={-10000.25f,-5000.125f,-1000.5f,1};
        CameraTransforms distant{p,current,p,previous};
        auto distantEvidence=liveEvidence;distantEvidence.rasterProjection=p;
        distantEvidence.rasterProjectionVerified=distantEvidence.jitterAppliedVerified=true;
        const double a=p[2].z,b=p[3].z,dx=-.25,dy=-.125,dz=-.5;
        const double x=dx*p[0].x/b,y=dy*p[1].y/b,z=dz*a/b;
        const std::array<float,16> reference{
            1,0,float(x),float(x*a),
            0,1,float(y),float(y*a),
            0,0,float(1+z),float(z*a),
            0,0,float(-dz/b),float(1-z)};
        DuniaTemporalRaw distantRaw{};distantRaw.currentToPrev=reference;
        DuniaConvention distantConvention{};
        assert(confirmDuniaNativeConvention(distantRaw,distant,distantEvidence,distantConvention));
        assert(distantConvention.verified);
        // Equal rotations cancel; the analytical relative translation is
        // unchanged even at this distant world origin.
        distant.worldToView[0]=distant.previousWorldToView[0]={.8f,0,.6f,0};
        distant.worldToView[2]=distant.previousWorldToView[2]={-.6f,0,.8f,0};
        assert(confirmDuniaNativeConvention(distantRaw,distant,distantEvidence,distantConvention));
        distantRaw.currentToPrev[2]+=.01f;
        assert(!confirmDuniaNativeConvention(distantRaw,distant,distantEvidence,distantConvention));
        distant.worldToView=id;distant.previousWorldToView=id;
        distant.previousWorldToView[3]={float(dx),float(dy),float(dz),1};
        distantRaw.currentToPrev=reference;
        assert(confirmDuniaNativeConvention(distantRaw,distant,distantEvidence,distantConvention));
    }
    // Resolve the omitted convention only from independent matching data.
    DuniaConvention automatic{};
    assert(confirmDuniaNativeConvention(liveRaw,liveCamera,liveEvidence,automatic));
    assert(automatic.verified&&automatic.unjitteredMatrix&&automatic.storage==MatrixStorage::columnMajor&&
           automatic.jitterUnits==JitterUnits::verifiedRaster);
    assert(assembleDuniaFrameConstants(liveRaw,automatic,liveCamera,liveEvidence,out)==A::ready);
    auto wrongConvention=automatic;wrongConvention.storage=MatrixStorage::rowMajor;
    assert(!confirmDuniaNativeConvention(liveRaw,liveCamera,liveEvidence,wrongConvention)&&wrongConvention.storage==MatrixStorage::rowMajor);
    wrongConvention=automatic;wrongConvention.unjitteredMatrix=false;
    assert(!confirmDuniaNativeConvention(liveRaw,liveCamera,liveEvidence,wrongConvention)&&!wrongConvention.unjitteredMatrix);
    auto wrongFrame=liveEvidence;wrongFrame.rasterProjectionFrame--;
    assert(!confirmDuniaNativeConvention(liveRaw,liveCamera,wrongFrame,automatic));
    wrongFrame=liveEvidence;wrongFrame.jitterAppliedVerified=false;
    assert(!confirmDuniaNativeConvention(liveRaw,liveCamera,wrongFrame,automatic));
    auto wrongMotion=liveRaw;wrongMotion.currentToPrev[0]+=0.25f;
    DuniaConvention unset{};
    assert(!confirmDuniaNativeConvention(wrongMotion,liveCamera,liveEvidence,unset)&&!unset.verified&&unset.storage==MatrixStorage::unknown);
    // The combined GPU reconstruction owns the output convention. Keep
    // the object/depth/density/coverage attestations separate.
    auto derivedMotion=liveEvidence;
    derivedMotion.motionVerified=derivedMotion.previousMinusCurrent=derivedMotion.motionYDown=false;
    derivedMotion.cameraMotionIncluded=derivedMotion.motionDilated=derivedMotion.motionJittered=sl::Boolean::eInvalid;
    const auto missingMotion=derivedMotion;
    assert(!completeDuniaReconstructedMotionContract(derivedMotion,automatic,false,true)&&!derivedMotion.motionVerified);
    assert(!completeDuniaReconstructedMotionContract(derivedMotion,automatic,true,false)&&!derivedMotion.motionVerified);
    assert(completeDuniaReconstructedMotionContract(derivedMotion,automatic,true,true));
    assert(derivedMotion.motionVerified&&derivedMotion.previousMinusCurrent&&derivedMotion.motionYDown&&
           !derivedMotion.cameraOnlyDiagnostic&&derivedMotion.cameraMotionIncluded==sl::Boolean::eTrue&&
           derivedMotion.motionDilated==sl::Boolean::eFalse&&derivedMotion.motionJittered==sl::Boolean::eFalse);
    assert(assembleDuniaFrameConstants(liveRaw,automatic,liveCamera,derivedMotion,out)==A::ready);
    auto cameraOnlyDiagnostic=missingMotion;
    assert(!completeDuniaCameraOnlyDiagnosticMotionContract(cameraOnlyDiagnostic,automatic,false,true)&&!cameraOnlyDiagnostic.motionVerified);
    assert(completeDuniaCameraOnlyDiagnosticMotionContract(cameraOnlyDiagnostic,automatic,true,true));
    assert(cameraOnlyDiagnostic.cameraOnlyDiagnostic&&cameraOnlyDiagnostic.motionVerified&&cameraOnlyDiagnostic.previousMinusCurrent&&cameraOnlyDiagnostic.motionYDown);
    assert(assembleDuniaFrameConstants(liveRaw,automatic,liveCamera,cameraOnlyDiagnostic,out)==A::missingEvidence);
    assert(assembleDuniaFrameConstants(liveRaw,automatic,liveCamera,cameraOnlyDiagnostic,out,true)==A::ready);
    assert(!completeDuniaReconstructedMotionContract(cameraOnlyDiagnostic,automatic,true,true));
    assert(out.mvecScale.x==1&&out.mvecScale.y==1);
    auto invalidContract=missingMotion;invalidContract.motionFrame--;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true)&&!invalidContract.motionVerified);
    invalidContract=missingMotion;invalidContract.depthVerified=false;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true));
    invalidContract=missingMotion;invalidContract.motionDilated=sl::Boolean::eTrue;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true));
    invalidContract=missingMotion;invalidContract.cameraMotionIncluded=sl::Boolean::eFalse;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true));
    invalidContract=missingMotion;invalidContract.motionUnits=MotionUnits::render_pixels;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true));
    invalidContract=derivedMotion;invalidContract.motionYDown=false;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true)&&!invalidContract.motionYDown);
    invalidContract=missingMotion;invalidContract.motionInvalidValue=0.f;
    assert(!completeDuniaReconstructedMotionContract(invalidContract,automatic,true,true));
    // Same actual 64x36 camera and temporal input, independent 96x54
    // reconstruction extent. Jitter and normalized motion remain in the
    // render-space convention. No fabricated render-size camera fields.
    {
        auto srEvidence=missingMotion;srEvidence.nativeResolution=false;
        srEvidence.outputWidth=96;srEvidence.outputHeight=54;
        CameraTransforms srCamera{};auto srRaw=liveRaw;
        assert(deriveDuniaNativeCamera(cameraWords,srCamera,srEvidence,srRaw));
        DuniaConvention srConvention{};
        assert(confirmDuniaNativeConvention(srRaw,srCamera,srEvidence,srConvention));
        assert(completeDuniaReconstructedMotionContract(srEvidence,srConvention,true,true));
        assert(assembleDuniaFrameConstants(srRaw,srConvention,srCamera,srEvidence,out)==A::ready);
        assert(out.mvecScale.x==1&&out.mvecScale.y==1&&std::abs(out.jitterOffset.x+.375f)<1e-6f);
        auto incompatible=srEvidence;incompatible.nativeResolution=true;
        assert(!deriveDuniaNativeCamera(cameraWords,srCamera,incompatible,srRaw));
        assert(!confirmDuniaNativeConvention(srRaw,srCamera,incompatible,srConvention));
        assert(!completeDuniaReconstructedMotionContract(incompatible,srConvention,true,true));
        incompatible=srEvidence;incompatible.renderWidth=96;incompatible.renderHeight=54;
        assert(!deriveDuniaNativeCamera(cameraWords,srCamera,incompatible,srRaw));
        incompatible=srEvidence;incompatible.outputHeight=80;
        assert(!confirmDuniaNativeConvention(srRaw,srCamera,incompatible,srConvention));
        assert(!completeDuniaReconstructedMotionContract(incompatible,srConvention,true,true));
    }
    // Previous focal scales may differ during aiming. Previous pose is
    // still translated, and the independent motion matrix must agree.
    auto priorProjection=rh;priorProjection[0].x*=1.25f;priorProjection[1].y*=1.25f;
    sl::float4x4 priorRaster{};
    assert(applyProjectionJitter(priorProjection,64,36,{.125f,-.25f},priorRaster));
    put(768,priorRaster);
    assert(deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    assert(std::abs(liveCamera.previousViewToClip[0].x-priorProjection[0].x)<1e-5f);
    assert(assembleDuniaFrameConstants(liveRaw,c,liveCamera,liveEvidence,out)==A::invalidTemporal);
    assert(!confirmDuniaNativeConvention(liveRaw,liveCamera,liveEvidence,automatic));
    expected.previousViewToClip=priorProjection;
    assert(cameraMatrices(expected,reference));
    for(unsigned i=0;i<4;++i){auto q=reference.clipToPrevClip[i];
        liveRaw.currentToPrev[i]=q.x;liveRaw.currentToPrev[4+i]=q.y;
        liveRaw.currentToPrev[8+i]=q.z;liveRaw.currentToPrev[12+i]=q.w;}
    assert(assembleDuniaFrameConstants(liveRaw,c,liveCamera,liveEvidence,out)==A::ready);
    assert(confirmDuniaNativeConvention(liveRaw,liveCamera,liveEvidence,automatic));
    auto inconsistent=priorRaster;inconsistent[0].x*=2;put(768,inconsistent);
    assert(!deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    inconsistent=priorRaster;inconsistent[3].z*=2;put(768,inconsistent);
    assert(!deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    put(768,priorRaster);
    cameraWords[208]=65;assert(!deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    cameraWords[208]=64;
    // Consecutive history must use the previous published camera. A new
    // current FOV/pose alone is not a mismatch (ordinary ADS and motion).
    CameraTransforms published{rh,id,rh,id};
    auto next=published;next.viewToClip=priorProjection;next.worldToView[3].x=-3.f;
    assert(nativeCameraHistoryMatches(published,next));
    next.previousViewToClip=priorProjection;
    assert(!nativeCameraHistoryMatches(published,next));
    next.previousViewToClip=rh;next.previousWorldToView[3].x=1.f;
    assert(!nativeCameraHistoryMatches(published,next));
    next.previousWorldToView=id;next.previousWorldToView[3].x=.0001f;
    assert(nativeCameraHistoryMatches(published,next));
    next.previousViewToClip[0].x=std::numeric_limits<float>::quiet_NaN();
    assert(!nativeCameraHistoryMatches(published,next));
    using B=sl::Boolean;
    assert(nativeDlaaHistoryReset(B::eFalse,false,true,true)==B::eFalse);
    assert(nativeDlaaHistoryReset(B::eTrue,false,true,true)==B::eTrue);
    assert(nativeDlaaHistoryReset(B::eInvalid,false,true,true)==B::eTrue);
    assert(nativeDlaaHistoryReset(B::eFalse,true,true,true)==B::eTrue);
    assert(nativeDlaaHistoryReset(B::eFalse,false,false,true)==B::eTrue);
    assert(nativeDlaaHistoryReset(B::eFalse,false,true,false)==B::eTrue);
    // Start from centered current and previous geometry, with independent
    // focal scales preserved. No mutation of inverse/previous projection.
    put(704,rh);put(768,priorProjection);cameraWords[210]=1.f/64;cameraWords[211]=1.f/36;
    const auto original=cameraWords;std::array<float,232> patched{};
    assert(fc4native::nativeCameraWordsCandidate(original.data(),64,36));
    assert(!fc4native::nativeCameraWordsCandidate(original.data(),65,36));
    auto badCandidate=original;badCandidate[104]=std::numeric_limits<float>::quiet_NaN();
    assert(!fc4native::nativeCameraWordsCandidate(badCandidate.data(),64,36));
    badCandidate=original;badCandidate[178]=.1f;
    assert(!fc4native::nativeCameraWordsCandidate(badCandidate.data(),64,36));
    badCandidate=original;badCandidate[206]=0.f;
    assert(!fc4native::nativeCameraWordsCandidate(badCandidate.data(),64,36));
    DuniaProjectionWitness witness;
    assert(!witness.matches(1,original)&&!witness.compatible(0,original)&&witness.compatible(1,original));
    witness.record(1,original);
    assert(witness.matches(1,original)&&!witness.matches(2,original));
    auto material=original;material[0]+=1.f;
    assert(witness.compatible(1,material)&&witness.matches(1,material));
    for(unsigned field:{32u,36u,88u,104u,120u,140u,176u,192u,208u,212u}){
        auto changed=original;changed[field]+=1.f;
        assert(!witness.compatible(1,changed)&&!witness.matches(1,changed)&&witness.compatible(2,changed));
    }
    // The inverse projection is redundant: independently valid rounding
    // differences do not change the decoded raster/temporal camera.
    auto redundantInverse=original;redundantInverse[88]+=1e-6f;
    assert(redundantInverse[88]!=original[88]);
    assert(!witness.matches(1,redundantInverse));
    assert(witness.matchesRasterCamera(1,redundantInverse,64,36));
    assert(witness.compatibleRasterCamera(1,redundantInverse,64,36));
    assert(!witness.matchesRasterCamera(1,redundantInverse,65,36));
    assert(!witness.matchesRasterCamera(2,redundantInverse,64,36));
    auto malformedInverse=original;malformedInverse[88]+=1.f;
    assert(!witness.matchesRasterCamera(1,malformedInverse,64,36));
    malformedInverse=original;malformedInverse[88]=std::numeric_limits<float>::quiet_NaN();
    assert(!witness.matchesRasterCamera(1,malformedInverse,64,36));
    for(unsigned field:{32u,36u,104u,120u,140u,176u,192u,208u,212u}){
        auto changed=redundantInverse;changed[field]+=1.f;
        assert(!witness.matchesRasterCamera(1,changed,64,36));
    }
    std::array<float,232> redundantPatch{},referencePatch{};
    assert(prepareDuniaRasterJitter(redundantInverse,64,36,{.25f,-.375f},redundantPatch));
    assert(prepareDuniaRasterJitter(original,64,36,{.25f,-.375f},referencePatch));
    for(unsigned k=0;k<232;++k)if(k<88||k>=104)assert(redundantPatch[k]==referencePatch[k]);
    // Real trial class 2 depth draw must not select previous-motion
    // constants for the entire frame. Current projection is still exact.
    DuniaProjectionWitness splitWitness;
    auto depthCamera=original;depthCamera[36]+=1.f;
    std::array<float,232> depthPatch{};
    assert(prepareDuniaRasterJitter(depthCamera,64,36,{.25f,-.375f},depthPatch));
    assert(splitWitness.compatibleDraw(1,depthCamera,64,36,false));
    splitWitness.recordDraw(1,depthCamera,false);
    assert(!splitWitness.matchesPublicationCamera(1,depthCamera,64,36));
    assert(splitWitness.compatibleDraw(1,original,64,36,true));
    splitWitness.recordDraw(1,original,true);
    assert(splitWitness.matchesPublicationCamera(1,original,64,36));
    assert(!splitWitness.matchesPublicationCamera(1,depthCamera,64,36));
    assert(splitWitness.compatibleDraw(1,depthCamera,64,36,false));
    assert(!splitWitness.compatibleDraw(1,depthCamera,64,36,true));
    assert(std::string_view(splitWitness.drawRefusal(1,depthCamera,64,36,true))=="frame_camera_prior_origin");
    assert(!splitWitness.drawRefusal(1,depthCamera,64,36,false));
    // A separately stored focal scale can round differently even when
    // the actual combined raster and all depth coefficients are exact.
    auto roundedFocal=original;
    roundedFocal[120]=std::nextafter(roundedFocal[120],std::numeric_limits<float>::infinity());
    roundedFocal[125]=std::nextafter(roundedFocal[125],std::numeric_limits<float>::infinity());
    std::array<float,232> roundedPatch{};
    assert(prepareDuniaRasterJitter(roundedFocal,64,36,{.25f,-.375f},roundedPatch));
    assert(splitWitness.compatibleDraw(1,roundedFocal,64,36,false));
    assert(!splitWitness.compatibleDraw(1,roundedFocal,64,36,true));
    for(unsigned k=176;k<192;++k)assert(roundedPatch[k]==referencePatch[k]);
    DuniaProjectionWitness focalFirst;
    focalFirst.recordDraw(1,roundedFocal,false);
    assert(focalFirst.compatibleDraw(1,original,64,36,true));
    focalFirst.recordDraw(1,original,true);
    assert(focalFirst.matchesPublicationCamera(1,original,64,36));
    assert(!focalFirst.matchesPublicationCamera(1,roundedFocal,64,36));
    for(unsigned field:{130u,131u,176u,180u,184u,188u}){
        auto changed=roundedFocal;
        changed[field]=std::nextafter(changed[field],std::numeric_limits<float>::infinity());
        assert(!focalFirst.compatibleDraw(1,changed,64,36,false));
    }
    const std::array<unsigned,7> fields{32,104,120,140,176,208,212};
    const std::array<std::string_view,7> reasons{"frame_camera_origin","frame_camera_view","frame_camera_projection",
        "frame_camera_view","frame_camera_current_vp","frame_camera_viewport","frame_camera_viewport"};
    for(unsigned n=0;n<fields.size();++n){
        auto changed=depthCamera;changed[fields[n]]+=1.f;
        assert(std::string_view(splitWitness.drawRefusal(1,changed,64,36,false))==reasons[n]);
    }
    for(unsigned field:{32u,104u,120u,140u,176u,208u,212u}){
        auto changed=depthCamera;changed[field]+=1.f;
        assert(!splitWitness.compatibleDraw(1,changed,64,36,false));
    }
    // Report simultaneous differences instead of hiding a changed
    // combined raster behind the first standalone projection failure.
    auto diagnostic=original;
    diagnostic[120]+=1.f;diagnostic[131]+=1.f;diagnostic[88]+=1.f;
    diagnostic[183]+=1.f;diagnostic[192]+=1.f;diagnostic[212]+=1.f;
    diagnostic[32]+=1.f;diagnostic[36]+=1.f;diagnostic[140]+=1.f;diagnostic[104]+=1.f;
    // CI638 water-shaped mismatch: combined XY and focal changes
    // with otherwise unchanged current view/depth. Do not mask the
    // authoritative raster difference behind the standalone projection.
    auto waterMismatch=original;
    waterMismatch[120]*=1.01f;waterMismatch[125]*=1.01f;
    waterMismatch[176]*=1.01f;waterMismatch[181]*=1.01f;
    assert(!splitWitness.compatibleDraw(1,waterMismatch,64,36,false));
    assert(std::string_view(splitWitness.drawRefusal(1,waterMismatch,64,36,false))=="frame_camera_current_vp");
    const auto mismatch=splitWitness.describeMismatch(1,diagnostic,true);
    assert(mismatch.available&&mismatch.temporalConsumer&&mismatch.projection==0x801u&&
        mismatch.inverseProjection==1u&&mismatch.combined==0x80u&&mismatch.previousCombined==1u&&
        mismatch.viewport==16u&&mismatch.origin==1u&&mismatch.priorOrigin==1u&&
        mismatch.view==1u&&mismatch.inverseView==1u);
    assert(!splitWitness.describeMismatch(2,diagnostic,true).available);
    // Exact original float words, including negative zero, retained
    // independently of any patch and never from another interval.
    DuniaCameraPair captured{};captured.interval=99;
    assert(!splitWitness.captureCurrentPair(2,diagnostic,captured)&&captured.interval==99);
    auto rawCandidate=diagnostic;rawCandidate[88]=-0.f;
    assert(splitWitness.captureCurrentPair(1,rawCandidate,captured)&&captured.interval==1);
    unsigned word=0;
    for(const auto& group:duniaCameraWordGroups)for(unsigned j=0;j<group.count;++j,++word){
        uint32_t expectedRef{},expectedCandidate{};
        std::memcpy(&expectedRef,&depthCamera[group.offset+j],4);
        std::memcpy(&expectedCandidate,&rawCandidate[group.offset+j],4);
        assert(captured.reference[word]==expectedRef&&captured.candidate[word]==expectedCandidate);
    }
    assert(word==108&&captured.candidate[0]==0x80000000u);
    const auto clean=splitWitness.describeMismatch(1,original,true);
    assert(clean.available&&!clean.projection&&!clean.combined&&!clean.previousCombined&&!clean.priorOrigin);
    auto malformedPrevious=depthCamera;malformedPrevious[204]=std::numeric_limits<float>::quiet_NaN();
    assert(!splitWitness.compatibleDraw(1,malformedPrevious,64,36,false));
    assert(std::string_view(splitWitness.drawRefusal(1,malformedPrevious,64,36,false))=="frame_camera_decode");
    splitWitness.recordDraw(2,depthCamera,false);
    assert(!splitWitness.matchesPublicationCamera(2,depthCamera,64,36));
    assert(!splitWitness.compatibleDraw(1,original,64,36,true));
    auto nextCamera=original;nextCamera[36]+=1.f;
    witness.record(2,nextCamera);
    assert(!witness.compatible(1,original)&&!witness.matches(2,original)&&witness.matches(2,nextCamera));
    sl::float4x4 replayRaster{};
    assert(prepareDuniaRasterJitter(original,64,36,{.25f,-.375f},patched,&replayRaster));
    {
        std::array<float,240> a{},b{};
        std::memcpy(a.data(),original.data(),sizeof(original));
        std::memcpy(b.data(),patched.data(),sizeof(patched));
        const auto proof=auditDuniaUploadPatch(a.data(),b.data(),1);
        assert(proof.allowed&&proof.epoch==1&&!auditDuniaUploadPatch(a.data(),b.data(),1,true).allowed);
        for(unsigned i=0;i<240;++i){
            b=a;uint32_t bits{};std::memcpy(&bits,&b[i],4);bits^=0x80000000u;std::memcpy(&b[i],&bits,4);
            const auto p=auditDuniaUploadPatch(a.data(),b.data(),2);
            assert(p.allowed==((i>=176&&i<184)||i==212||i==213));
            assert(p.changed[i/32]==(uint32_t(1)<<(i%32)));
            assert(auditDuniaUploadPatch(a.data(),b.data(),2,true).allowed==(i==212||i==213));
        }
        assert(!auditDuniaUploadPatch(a.data(),a.data(),0).allowed);
    }
    // Float equality would miss +0/-0 changes. All nonpatched words
    // must retain their exact IEEE754 representation, not merely value.
    for(unsigned i=0;i<232;++i)if(!(i>=176&&i<184)&&i!=212&&i!=213)
        assert(std::memcmp(&patched[i],&original[i],sizeof(float))==0);
    auto signedZero=original;signedZero[0]=-0.0f;
    for(const sl::float2 shift: {sl::float2{0.f,0.f},sl::float2{.25f,-.375f},sl::float2{-.5f,.5f}}){
        std::array<float,232> candidate{};
        assert(prepareDuniaRasterJitter(signedZero,64,36,shift,candidate));
        for(unsigned i=0;i<232;++i)if(!(i>=176&&i<184)&&i!=212&&i!=213)
            assert(std::memcmp(&candidate[i],&signedZero[i],sizeof(float))==0);
    }
    assert(patched[212]==.25f&&patched[213]==-.375f);
    assert(deriveDuniaNativeCamera(patched,liveCamera,liveEvidence,liveRaw));
    for(unsigned i=0;i<4;++i){
        auto a=replayRaster[i],b=liveEvidence.rasterProjection[i];
        assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w);
    }
    assert(assembleDuniaFrameConstants(liveRaw,c,liveCamera,liveEvidence,out)==A::ready);
    assert(std::abs(out.jitterOffset.x-.25f)<1e-5f&&std::abs(out.jitterOffset.y+.375f)<1e-5f);
    const auto validPatch=patched;
    assert(!prepareDuniaRasterJitter(validPatch,64,36,{.25f,0},patched)&&patched==validPatch);
    auto invalid=original;invalid[212]=1.f;
    assert(!prepareDuniaRasterJitter(invalid,64,36,{.25f,0},patched)&&patched==validPatch);
    assert(!prepareDuniaRasterJitter(original,64,36,{.75f,0},patched,&replayRaster)&&patched==validPatch);
    for(unsigned i=0;i<4;++i){
        auto a=replayRaster[i],b=liveEvidence.rasterProjection[i];
        assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w);
    }
    // Native subpixel residual and native motion offset may each be
    // within tolerance but disagree with one another. Reject their sum.
    auto contradictory=original;
    contradictory[178]-=2.f*.00075f/64;
    contradictory[212]=-.00075f;
    assert(!prepareDuniaRasterJitter(contradictory,64,36,{.25f,0},patched,&replayRaster)&&patched==validPatch);
    for(unsigned i=0;i<4;++i){
        auto a=replayRaster[i],b=liveEvidence.rasterProjection[i];
        assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w);
    }
    // A distinct compensated material can keep independent view matrices.
    // Only its two offsets change; the raster camera has its own full proof.
    auto psSource=original;psSource[104]+=1.f;psSource[176]+=1.f;
    std::array<float,232> psPatch{};
    assert(prepareDuniaMaterialPixelOffsets(original,psSource,64,36,{.25f,-.375f},psPatch));
    for(unsigned k=0;k<232;++k)
        assert(psPatch[k]==(k==212?.25f:k==213?-.375f:psSource[k]));
    const auto goodPsPatch=psPatch;
    psSource[212]=.0005f;
    assert(!prepareDuniaMaterialPixelOffsets(original,psSource,64,36,{.25f,-.375f},psPatch)&&psPatch==goodPsPatch);
    psSource[212]=original[212];psSource[208]+=1.f;
    assert(!prepareDuniaMaterialPixelOffsets(original,psSource,64,36,{.25f,-.375f},psPatch)&&psPatch==goodPsPatch);
    assert(!prepareDuniaMaterialPixelOffsets(original,original,64,36,{.75f,0},psPatch)&&psPatch==goodPsPatch);
    // Pure math cache: exact source and offset key; no acceptance of a
    // modified camera, extent or stale GPU state follows from a cache hit.
    DuniaRasterJitterCache cache;
    std::array<float,232> cached{};bool reused=true;
    assert(cache.prepare(original,64,36,{.25f,-.375f},cached,&reused)&&!reused&&cached==validPatch);
    auto distinct=original;distinct[0]+=1.f;
    std::array<float,232> expectedDistinct{};
    assert(prepareDuniaRasterJitter(distinct,64,36,{.25f,-.375f},expectedDistinct));
    assert(cache.prepare(distinct,64,36,{.25f,-.375f},cached,&reused)&&!reused&&cached==expectedDistinct);
    assert(cache.prepare(original,64,36,{.25f,-.375f},cached,&reused)&&reused&&cached==validPatch);
    assert(cache.prepare(distinct,64,36,{.25f,-.375f},cached,&reused)&&reused&&cached==expectedDistinct);
    assert(!cache.prepare(original,65,36,{.25f,-.375f},cached,&reused)&&!reused&&cached==expectedDistinct);
    assert(!cache.prepare(contradictory,64,36,{.25f,0},cached,&reused)&&!reused&&cached==expectedDistinct);
    assert(!cache.prepare(original,64,36,{.75f,0},cached,&reused)&&!reused&&cached==expectedDistinct);
    std::array<float,232> alternate{};
    assert(prepareDuniaRasterJitter(original,64,36,{-.25f,.375f},alternate));
    assert(cache.prepare(original,64,36,{-.25f,.375f},cached,&reused)&&!reused&&cached==alternate);
    assert(cache.prepare(original,64,36,{-.25f,.375f},cached,&reused)&&reused&&cached==alternate);
    auto alias=distinct;
    assert(cache.prepare(alias,64,36,{.25f,-.375f},alias,&reused)&&reused&&alias==expectedDistinct);
    cameraWords=original;liveEvidence.rasterProjectionVerified=false;
    assert(deriveDuniaNativeCamera(cameraWords,liveCamera,liveEvidence,liveRaw));
    assert(assembleDuniaFrameConstants(liveRaw,c,liveCamera,liveEvidence,out)==A::missingEvidence);
}
