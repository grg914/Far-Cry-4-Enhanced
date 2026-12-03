#pragma once
#include <sl.h>
#include <sl_dlss.h>
#include <cstdint>
namespace fc4 {
// Caller must supply resources from a verified engine integration, never guessed pointers.
struct Texture { void* native{}; uint32_t width{},height{},samples{}; };
struct Frame {
    Texture color, output, depth, motion, exposure;
    sl::Constants constants{};
    uint32_t index{};
    void* context{};
    bool semanticsVerified{}, resolutionSeparated{}, stateRestoreReady{}, hudSeparate{};
    bool colorHDR{}, autoExposure{};
    float preExposure{1.f};
};
struct Api {
    PFun_slInit* init{}; PFun_slShutdown* shutdown{};
    PFun_slSetD3DDevice* device{}; PFun_slIsFeatureSupported* supported{};
    PFun_slUpgradeInterface* upgrade{};
    PFun_slDLSSGetOptimalSettings* optimal{}; PFun_slDLSSSetOptions* options{};
    PFun_slGetNewFrameToken* token{}; PFun_slSetConstants* constants{};
    PFun_slSetTagForFrame* tag{}; PFun_slEvaluateFeature* evaluate{};
    PFun_slFreeResources* freeResources{};
};
enum class QualityMode : uint32_t { quality=0, balanced=1, performance=2, dlaa=3 };
constexpr bool validMode(QualityMode m) noexcept {return m==QualityMode::quality||m==QualityMode::balanced||m==QualityMode::performance||m==QualityMode::dlaa;}
struct Config { uint32_t width{3840},height{2160}; bool experimentalM{}; bool enabled{}; QualityMode mode{QualityMode::quality}; bool reflex{}; };
enum class Outcome { ready, rendered, disabled, missing_evidence, invalid_resources, invalid_constants, api_failure };
struct Reply { Outcome outcome; sl::Result result{sl::Result::eOk}; const char* stage{}; };
sl::Preferences preferences(const wchar_t** paths, uint32_t count, uint32_t appId, const char* projectId,const char* engineVersion=nullptr,bool reflex=false);
sl::DLSSOptions optionsFor(const Config&,bool hdr,bool autoExposure,float preExposure);
Reply validate(const Config&,const Frame&,const sl::DLSSOptimalSettings&);
// Host owns SDK/device lifetime and must run this on render thread, restore state even on failure,
// and fall back to original renderer. No game hook or automatic initialization in this library.
class Adapter {
    Api api_; Config cfg_; sl::ViewportHandle viewport_{0u};
    sl::DLSSOptimalSettings optimal_{}; bool ready_{}, evaluated_{}; bool hdr_{}, autoExposure_{};
    uint32_t lastIndex_{};
    // Exclusive viewport owner; all other options are immutable while prepared.
    bool optionsKnown_{};float appliedExposure_{};
public:
    Adapter(Api a,Config c):api_(a),cfg_(c){}
    Adapter(const Adapter&)=delete; Adapter& operator=(const Adapter&)=delete;
    Reply prepare(bool hdr,bool autoExposure,float preExposure);
    Reply evaluate(const Frame&,const sl::FrameToken* sharedToken=nullptr);
    Reply release();
    const sl::DLSSOptimalSettings& settings() const {return optimal_;}
};
}
