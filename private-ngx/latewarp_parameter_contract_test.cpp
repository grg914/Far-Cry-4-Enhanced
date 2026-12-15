#include "latewarp_parameter_contract.hpp"
#include <map>
#include <string>
#include <cstdio>
struct Resource {};
struct Recorder {
    std::map<std::string,Resource*> resources;
    std::map<std::string,void*> pointers;
    std::map<std::string,unsigned> values;
    void resource(const char* k,Resource* v){resources[k]=v;}
    void pointer(const char* k,void* v){pointers[k]=v;}
    void ui(const char* k,unsigned v){values[k]=v;}
};
int main(){
    Resource s,u,d,m,o;float target[16]{},projection[16]{},rendered[16]{};
    fc4warp::Inputs<Resource> in{&s,&u,&d,&m,&o,target,projection,rendered,projection,1280,720,2};
    Recorder p;
    if(!fc4warp::writeCreation(p,1280,720)||p.values.size()!=2||p.values["Latewarp.Output.Width"]!=1280||p.values["Latewarp.Output.Height"]!=720)return 1;
    p={};
    if(!fc4warp::writeEvaluation(p,in)||p.resources.size()!=7||p.pointers.size()!=5||p.values.size()!=33)return 2;
    if(p.resources["Latewarp.HudlessColor"]!=&s||p.resources["Latewarp.Backbuffer"]!=&s||p.resources["Latewarp.UIColorAlpha"]!=&u||
       p.resources["Depth"]!=&d||p.resources["MotionVectors"]!=&m||p.resources["Output"]!=&o||p.resources["Latewarp.NoWarpMask"]!=nullptr)return 3;
    if(p.pointers["Latewarp.WorldToViewMatrix"]!=target||p.pointers["Latewarp.ViewToClipMatrix"]!=projection||
       p.pointers["Latewarp.PrevRenderedWorldToViewMatrix"]!=rendered||p.pointers["Latewarp.PrevRenderedViewToClipMatrix"]!=projection||
       p.pointers["Latewarp.MatrixBuffer"]!=nullptr)return 4;
    for(const char* k:{"Latewarp.Backbuffer","Latewarp.HudlessColor","Latewarp.UIColorAlpha","Latewarp.Depth","Latewarp.MV","Latewarp.Output","Latewarp.NoWarpMask"}){
        std::string b=k;
        if(p.values.at(b+".Subrect.Base.X")||p.values.at(b+".Subrect.Base.Y")||p.values.at(b+".Subrect.Width")!=1280||p.values.at(b+".Subrect.Height")!=720)return 5;
    }
    if(p.values.at("Latewarp.DepthInverted")||p.values.at("Latewarp.EvalFlags")||p.values.at("Latewarp.UsePremultiplyUIAlpha")||
       p.values.at("Latewarp.IsRenderedFrame")||p.values.at("Latewarp.FrameID")!=2)return 6;
    p={};in.output=&s;if(fc4warp::writeEvaluation(p,in)||!p.resources.empty()||!p.pointers.empty()||!p.values.empty())return 7;
    in.output=&o;in.frame=0;if(fc4warp::writeEvaluation(p,in)||!p.values.empty())return 8;
    in.frame=1;in.targetView=nullptr;if(fc4warp::writeEvaluation(p,in)||!p.values.empty())return 9;
    if(fc4warp::writeCreation(p,0,720)||!p.values.empty())return 10;
    in.targetView=target;in.depthConvention=fc4warp::DepthConvention::reverseZ;
    if(!fc4warp::writeEvaluation(p,in)||p.values.size()!=33||p.values.at("Latewarp.DepthInverted")!=1||
       p.values.at("Latewarp.FrameID")!=1||p.pointers.at("Latewarp.ViewToClipMatrix")!=projection)return 11;
    p={};in.depthConvention=static_cast<fc4warp::DepthConvention>(99);
    if(fc4warp::writeEvaluation(p,in)||!p.resources.empty()||!p.values.empty())return 12;
    using fc4warp::FeatureState;using fc4warp::ExtentAction;using fc4warp::extentAction;
    if(extentAction(FeatureState::empty,0,0,1280,720,true)!=ExtentAction::create||
       extentAction(FeatureState::ready,1280,720,1280,720,true)!=ExtentAction::reuse||
       extentAction(FeatureState::ready,1280,720,1920,1080,true)!=ExtentAction::retireThenCreate||
       extentAction(FeatureState::ready,1280,720,1920,1080,false)!=ExtentAction::refuse||
       extentAction(FeatureState::ready,1280,720,0,720,true)!=ExtentAction::refuse||
       extentAction(FeatureState::allocated,0,0,1280,720,true)!=ExtentAction::refuse||
       extentAction(FeatureState::terminal,1280,720,1280,720,true)!=ExtentAction::refuse||
       extentAction(FeatureState::empty,0,0,16385,720,true)!=ExtentAction::refuse)return 13;
    if(!fc4warp::newerFrame(4,5)||fc4warp::newerFrame(4,4)||fc4warp::newerFrame(4,3)||
       fc4warp::newerFrame(0xffffffffu,0)||fc4warp::newerFrame(0,0))return 14;
    using fc4warp::SessionState;using fc4warp::SessionAction;using fc4warp::sessionAction;
    if(sessionAction(SessionState::fresh,true,false)!=SessionAction::start||
       sessionAction(SessionState::fresh,false,false)!=SessionAction::start||
       sessionAction(SessionState::warpOnly,true,true)!=SessionAction::reuse||
       sessionAction(SessionState::sr,false,true)!=SessionAction::reuse||
       sessionAction(SessionState::warpOnly,false,true)!=SessionAction::refuse||
       sessionAction(SessionState::sr,true,true)!=SessionAction::refuse||
       sessionAction(SessionState::warpOnly,true,false)!=SessionAction::refuse||
       sessionAction(SessionState::sr,false,false)!=SessionAction::refuse||
       sessionAction(SessionState::terminal,true,true)!=SessionAction::refuse||
       sessionAction(SessionState::terminal,false,true)!=SessionAction::refuse)return 15;
    std::puts("Latewarp original parameter recipe, session and extent/retirement policy passed.");return 0;
}
