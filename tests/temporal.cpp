#include "temporal.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace fc4;
static sl::float4x4 identity(){sl::float4x4 m{};for(unsigned i=0;i<4;++i)m[i]={float(i==0),float(i==1),float(i==2),float(i==3)};return m;}
static bool eq(float x,float y){return std::abs(x-y)<1e-5f;}
int main(){auto id=identity();sl::float4x4 inv{};assert(invertMatrix(id,inv)&&inv[3].w==1);auto singular=id;singular[1]=singular[0];assert(!invertMatrix(singular,inv));assert(inv[3].w==1);auto projection=id;projection[0].x=2;projection[1].y=3;auto previous=id;previous[3].x=4;CameraTransforms t{projection,id,projection,previous};sl::Constants c{};assert(cameraMatrices(t,c));assert(eq(c.clipToCameraView[0].x,.5f));assert(eq(c.clipToPrevClip[3].x,8));assert(eq(c.prevClipToClip[3].x,-8));t.previousWorldToView=singular;assert(!cameraMatrices(t,c)&&eq(c.clipToPrevClip[3].x,8));sl::float2 s{};assert(motionScale(MotionUnits::render_pixels,2560,1440,3840,2160,true,true,s));assert(eq(s.x,1.f/2560)&&eq(s.y,1.f/1440));assert(motionScale(MotionUnits::ndc,2560,1440,3840,2160,false,false,s)&&eq(s.x,-.5f)&&eq(s.y,.5f));assert(!motionScale(MotionUnits::render_pixels,0,1440,3840,2160,true,true,s));auto j=referenceJitter(0,8);assert(eq(j.x,0)&&eq(j.y,-1.f/6));assert(eq(referenceJitter(8,8).y,j.y));assert(referenceJitter(0,0).x==sl::INVALID_FLOAT);
    // Stationary rotated view at a distant origin. Rounding its inverse
    // translation to FP32 introduces artificial motion in reverse-Z.
    {
        sl::float4x4 p{};
        p[0]={1.234567f,0,0,0};p[1]={0,2.34567f,0,0};
        p[2]={0,0,.0000125f,-1};p[3]={0,0,.10000125f,0};
        auto v=id;v[0]={.8f,0,.6f,0};v[2]={-.6f,0,.8f,0};
        v[3]={-12345.25f,4567.125f,-7890.5f,1};
        CameraTransforms stationary{p,v,p,v};sl::Constants result{};
        assert(cameraMatrices(stationary,result));
        for(unsigned i=0;i<4;++i){
            const auto r=result.clipToPrevClip[i],q=result.prevClipToClip[i],expected=id[i];
            assert(eq(r.x,expected.x)&&eq(r.y,expected.y)&&eq(r.z,expected.z)&&eq(r.w,expected.w));
            assert(eq(q.x,expected.x)&&eq(q.y,expected.y)&&eq(q.z,expected.z)&&eq(q.w,expected.w));
        }
        stationary.previousWorldToView[3].x+=.25f;
        stationary.previousWorldToView[3].z+=.5f;
        assert(cameraMatrices(stationary,result));
        const auto moved=result.clipToPrevClip;
        // Reference in camera-relative coordinates has the same translation.
        auto delta=id;delta[3]={.25f,0,.5f,1};
        stationary.worldToView=id;stationary.previousWorldToView=delta;
        assert(cameraMatrices(stationary,result));
        for(unsigned i=0;i<4;++i){
            const auto r=moved[i],q=result.clipToPrevClip[i];
            assert(eq(r.x,q.x)&&eq(r.y,q.y)&&eq(r.z,q.z)&&eq(r.w,q.w));
        }
    }
    sl::float2 scheduled{9,9};
    assert(!nativeDlaaJitter(0,3840,2160,scheduled)&&scheduled.x==9);
    assert(!nativeDlaaJitter(1,0,2160,scheduled)&&scheduled.x==9);
    assert(!nativeDlaaJitter(1,16385,2160,scheduled)&&scheduled.x==9);
    for(uint64_t i=1;i<=64;++i){
        assert(nativeDlaaJitter(i,3840,2160,scheduled));
        auto expected=referenceJitter(static_cast<uint32_t>((i-1)%8),8);
        assert(eq(scheduled.x,expected.x)&&eq(scheduled.y,expected.y));
        sl::float2 repeated{};
        assert(nativeDlaaJitter(i,3840,2160,repeated)&&repeated.x==scheduled.x&&repeated.y==scheduled.y);
    }
    assert(nativeDlaaJitter(UINT64_MAX,3840,2160,scheduled));
    assert(eq(scheduled.x,referenceJitter(6,8).x)&&eq(scheduled.y,referenceJitter(6,8).y));
    for(unsigned i=0;i<10000;++i){j=referenceJitter(i,32);assert(j.x>=-.5f&&j.x<.5f&&j.y>=-.5f&&j.y<.5f);}for(float sign:{1.f,-1.f}){
    sl::float4x4 p{};p[0]={1.5f,0,0,0};p[1]={0,2.5f,0,0};p[2]={0,0,sign*-.0000125f,sign};p[3]={0,0,.10000125f,0};
    for(unsigned i=0;i<32;++i){
        auto offset=referenceJitter(i,32);sl::float4x4 raster{};sl::float2 measured{};
        assert(applyProjectionJitter(p,2560,1440,offset,raster));
        assert(measureProjectionJitter(p,raster,2560,1440,measured)&&eq(measured.x,offset.x)&&eq(measured.y,offset.y));
        // For a front-facing point, actual post-divide screen displacement
        // is invariant to view-axis sign and distance; depth is unchanged.
        for(float distance:{.2f,10.f,1000.f}){
            float z=sign*distance;
            assert(eq((z*raster[2].x/(z*raster[2].w))*1280,offset.x));
            assert(eq(-(z*raster[2].y/(z*raster[2].w))*720,offset.y));
            assert(raster[2].z==p[2].z&&raster[3].z==p[3].z);
        }
        // A non-axis-aligned rotation mixes W into multiple rows.
        // Compose analytically with a rotation around Y, rather than reusing
        // the code under test to build the reference matrix.
        const float cs=.8f,sn=.6f;
        sl::float4x4 combined{},expected{},shifted{};
        combined[0]={cs*p[0].x,0,sn*p[2].z,sn*p[2].w};
        combined[1]=p[1];
        combined[2]={-sn*p[0].x,0,cs*p[2].z,cs*p[2].w};
        combined[3]=p[3];
        expected[0]={cs*raster[0].x+sn*raster[2].x,sn*raster[2].y,combined[0].z,combined[0].w};
        expected[1]=raster[1];
        expected[2]={-sn*raster[0].x+cs*raster[2].x,cs*raster[2].y,combined[2].z,combined[2].w};
        expected[3]=raster[3];
        assert(applyCombinedProjectionJitter(combined,2560,1440,offset,shifted));
        sl::float2 combinedMeasured{};
        assert(measureCombinedProjectionJitter(combined,shifted,2560,1440,combinedMeasured));
        assert(std::abs(combinedMeasured.x-offset.x)<.001f&&std::abs(combinedMeasured.y-offset.y)<.001f);
        for(unsigned k=0;k<4;++k){
            assert(std::abs(shifted[k].x-expected[k].x)<2e-7f);
            assert(std::abs(shifted[k].y-expected[k].y)<2e-7f);
            assert(shifted[k].z==combined[k].z&&shifted[k].w==combined[k].w);
        }
        // Test homogeneous division independently at several positions.
        for(float vx:{-.2f,.2f})for(float vz:{sign*2.f,sign*20.f}){
            const double aW=double(vx)*combined[0].w+double(vz)*combined[2].w;
            const double ax=double(vx)*combined[0].x+double(vz)*combined[2].x;
            const double bx=double(vx)*shifted[0].x+double(vz)*shifted[2].x;
            const double by=double(vx)*shifted[0].y+double(vz)*shifted[2].y;
            assert(std::abs((bx-ax)/aW*1280-offset.x)<.0003);
            assert(std::abs(-by/aW*720-offset.y)<.0003);
        }
        auto alias=combined;
        assert(applyCombinedProjectionJitter(alias,2560,1440,offset,alias));
        assert(alias[0].x==shifted[0].x&&alias[2].y==shifted[2].y);
        auto unchanged=combined;
        assert(!applyCombinedProjectionJitter(combined,0,1440,offset,unchanged)&&unchanged[0].x==combined[0].x);
        assert(!applyCombinedProjectionJitter(id,2560,1440,offset,unchanged)&&unchanged[0].x==combined[0].x);
        assert(!applyCombinedProjectionJitter(combined,2560,1440,{.6f,0},unchanged)&&unchanged[0].x==combined[0].x);
        raster[0].x*=1.01f;measured={9,9};
        assert(!measureProjectionJitter(p,raster,2560,1440,measured)&&measured.x==9);
    }
    // Known off-axis baseline: the existing optical center is not jitter.
    auto offAxis=p;offAxis[2].x=.125f;offAxis[2].y=-.0625f;
    sl::float4x4 offShift{};sl::float2 offMeasured{};
    assert(applyCombinedProjectionJitter(offAxis,3840,2160,{.25f,-.375f},offShift));
    assert(measureCombinedProjectionJitter(offAxis,offShift,3840,2160,offMeasured));
    assert(std::abs(offMeasured.x-.25f)<.001f&&std::abs(offMeasured.y+.375f)<.001f);
    assert(!measureProjectionJitter(offAxis,offShift,3840,2160,offMeasured)); // legacy centered-only contract
    auto corrupt=offShift;corrupt[0].x*=1.01f;offMeasured={9,9};
    assert(!measureCombinedProjectionJitter(offAxis,corrupt,3840,2160,offMeasured)&&offMeasured.x==9);
    corrupt=offShift;corrupt[2].z*=2;
    assert(!measureCombinedProjectionJitter(offAxis,corrupt,3840,2160,offMeasured)&&offMeasured.x==9);
    auto rotated=p;rotated[0]={.8f*p[0].x,0,.6f*p[2].z,.6f*p[2].w};
    rotated[2]={-.6f*p[0].x,0,.8f*p[2].z,.8f*p[2].w};
    assert(applyCombinedProjectionJitter(rotated,3840,2160,{.25f,-.375f},offShift));
    corrupt=offShift;corrupt[0].x+=.00002f;
    assert(!measureCombinedProjectionJitter(rotated,corrupt,3840,2160,offMeasured)&&offMeasured.x==9);
    assert(!measureCombinedProjectionJitter(id,id,3840,2160,offMeasured)&&offMeasured.x==9);
    auto invalid=p;assert(!applyProjectionJitter(p,2560,1440,{.6f,0},invalid)&&invalid[2].x==0);
    invalid[2].x=.001f;sl::float2 measured{9,9};assert(!measureProjectionJitter(p,invalid,2560,1440,measured)&&measured.x==9);
}std::cout<<"PASS: matrix inversion, reprojection, singular rejection, motion units/sign, jitter bounds and wrap. Synthetic input only.\n";}
