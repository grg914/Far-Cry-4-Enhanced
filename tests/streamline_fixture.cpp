#include <sl.h>
#include <sl_dlss.h>
#include <cstring>
// Original test doubles, no vendor runtime, no rendering.
extern "C" sl::Result slInit(const sl::Preferences&,uint64_t){return sl::Result::eOk;}
extern "C" sl::Result slShutdown(){return sl::Result::eOk;}
#ifndef FC4_INCOMPLETE_FIXTURE
extern "C" sl::Result slSetD3DDevice(void*){return sl::Result::eOk;}
extern "C" sl::Result slIsFeatureSupported(sl::Feature,const sl::AdapterInfo&){return sl::Result::eOk;}
extern "C" sl::Result slUpgradeInterface(void**){return sl::Result::eOk;}
extern "C" sl::Result slGetNewFrameToken(sl::FrameToken*&,const uint32_t*){return sl::Result::eErrorInvalidState;}
extern "C" sl::Result slSetConstants(const sl::Constants&,const sl::FrameToken&,const sl::ViewportHandle&){return sl::Result::eErrorInvalidState;}
extern "C" sl::Result slSetTagForFrame(const sl::FrameToken&,const sl::ViewportHandle&,const sl::ResourceTag*,uint32_t,sl::CommandBuffer*){return sl::Result::eErrorInvalidState;}
extern "C" sl::Result slEvaluateFeature(sl::Feature,const sl::FrameToken&,const sl::BaseStructure**,uint32_t,sl::CommandBuffer*){return sl::Result::eErrorInvalidState;}
extern "C" sl::Result slFreeResources(sl::Feature,const sl::ViewportHandle&){return sl::Result::eOk;}
static sl::Result optimal(const sl::DLSSOptions& o,sl::DLSSOptimalSettings& s){
    if(o.mode!=sl::DLSSMode::eMaxQuality||o.outputWidth!=3840||o.outputHeight!=2160)return sl::Result::eErrorInvalidParameter;
    s.optimalRenderWidth=2560;s.optimalRenderHeight=1440;
    s.renderWidthMin=2304;s.renderHeightMin=1296;s.renderWidthMax=2560;s.renderHeightMax=1440;
    return sl::Result::eOk;
}
static sl::Result options(const sl::ViewportHandle&,const sl::DLSSOptions&){return sl::Result::eOk;}
extern "C" sl::Result slGetFeatureFunction(sl::Feature f,const char* name,void*& out){
    out=nullptr;if(f!=sl::kFeatureDLSS||!name)return sl::Result::eErrorInvalidParameter;
    if(std::strcmp(name,"slDLSSGetOptimalSettings")==0)out=reinterpret_cast<void*>(&optimal);
    else if(std::strcmp(name,"slDLSSSetOptions")==0)out=reinterpret_cast<void*>(&options);
    return out?sl::Result::eOk:sl::Result::eErrorFeatureMissing;
}
#endif
