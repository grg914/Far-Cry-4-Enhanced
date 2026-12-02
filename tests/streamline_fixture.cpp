#include <sl.h>
#include <sl_dlss.h>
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
extern "C" sl::Result slGetFeatureFunction(sl::Feature,const char*,void*&){return sl::Result::eErrorInvalidState;}
#endif
