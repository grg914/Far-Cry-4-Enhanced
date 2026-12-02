#include <sl.h>
#include <sl_dlss.h>
// Original test doubles, no vendor runtime, no rendering.
extern "C" __declspec(dllexport) sl::Result slInit(const sl::Preferences&,uint64_t){return sl::Result::eOk;}
extern "C" __declspec(dllexport) sl::Result slShutdown(){return sl::Result::eOk;}
#ifndef FC4_INCOMPLETE_FIXTURE
extern "C" __declspec(dllexport) sl::Result slSetD3DDevice(void*){return sl::Result::eOk;}
extern "C" __declspec(dllexport) sl::Result slIsFeatureSupported(sl::Feature,const sl::AdapterInfo&){return sl::Result::eOk;}
extern "C" __declspec(dllexport) sl::Result slUpgradeInterface(void**){return sl::Result::eOk;}
extern "C" __declspec(dllexport) sl::Result slGetNewFrameToken(sl::FrameToken*&,const uint32_t*){return sl::Result::eErrorInvalidState;}
extern "C" __declspec(dllexport) sl::Result slSetConstants(const sl::Constants&,const sl::FrameToken&,const sl::ViewportHandle&){return sl::Result::eErrorInvalidState;}
extern "C" __declspec(dllexport) sl::Result slSetTagForFrame(const sl::FrameToken&,const sl::ViewportHandle&,const sl::ResourceTag*,uint32_t,sl::CommandBuffer*){return sl::Result::eErrorInvalidState;}
extern "C" __declspec(dllexport) sl::Result slEvaluateFeature(sl::Feature,const sl::FrameToken&,const sl::BaseStructure**,uint32_t,sl::CommandBuffer*){return sl::Result::eErrorInvalidState;}
extern "C" __declspec(dllexport) sl::Result slFreeResources(sl::Feature,const sl::ViewportHandle&){return sl::Result::eOk;}
extern "C" __declspec(dllexport) sl::Result slGetFeatureFunction(sl::Feature,const char*,void*&){return sl::Result::eErrorInvalidState;}
#endif
