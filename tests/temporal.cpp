#include "temporal.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace fc4;
static sl::float4x4 identity(){sl::float4x4 m{};for(unsigned i=0;i<4;++i)m[i]={float(i==0),float(i==1),float(i==2),float(i==3)};return m;}
static bool eq(float x,float y){return std::abs(x-y)<1e-5f;}
int main(){auto id=identity();sl::float4x4 inv{};assert(invertMatrix(id,inv)&&inv[3].w==1);auto singular=id;singular[1]=singular[0];assert(!invertMatrix(singular,inv));assert(inv[3].w==1);auto projection=id;projection[0].x=2;projection[1].y=3;auto previous=id;previous[3].x=4;CameraTransforms t{projection,id,projection,previous};sl::Constants c{};assert(cameraMatrices(t,c));assert(eq(c.clipToCameraView[0].x,.5f));assert(eq(c.clipToPrevClip[3].x,8));assert(eq(c.prevClipToClip[3].x,-8));t.previousWorldToView=singular;assert(!cameraMatrices(t,c)&&eq(c.clipToPrevClip[3].x,8));sl::float2 s{};assert(motionScale(MotionUnits::render_pixels,2560,1440,3840,2160,true,true,s));assert(eq(s.x,1.f/2560)&&eq(s.y,1.f/1440));assert(motionScale(MotionUnits::ndc,2560,1440,3840,2160,false,false,s)&&eq(s.x,-.5f)&&eq(s.y,.5f));assert(!motionScale(MotionUnits::render_pixels,0,1440,3840,2160,true,true,s));auto j=referenceJitter(0,8);assert(eq(j.x,0)&&eq(j.y,-1.f/6));assert(eq(referenceJitter(8,8).y,j.y));assert(referenceJitter(0,0).x==sl::INVALID_FLOAT);for(unsigned i=0;i<10000;++i){j=referenceJitter(i,32);assert(j.x>=-.5f&&j.x<.5f&&j.y>=-.5f&&j.y<.5f);}std::cout<<"PASS: matrix inversion, reprojection, singular rejection, motion units/sign, jitter bounds and wrap. Synthetic input only.\n";}
