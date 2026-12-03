#pragma once
#include <sl.h>
#include <sl_reflex.h>
#include <array>
#include <cstdint>
namespace fc4 {
struct ReflexApi {
    PFun_slGetNewFrameToken* token{};
    PFun_slReflexGetState* state{};
    PFun_slReflexSetOptions* options{};
    PFun_slReflexSleep* sleep{};
    PFun_slPCLSetMarker* marker{};
    PFun_slPCLGetState* pclState{};
};
struct ReflexTiming {
    uint32_t frame{};
    double simulationToGpuEndMs{};
};
// Controlled serial host only. All calls on the session owner thread.
// Actual boundaries must be independently established in the engine;
// this class must never manufacture simulation or input events from Present.
class ReflexSession {
    ReflexApi api_{};
    sl::FrameToken* token_{};
    uint32_t index_{},lastIndex_{},message_{};
    unsigned stage_{};
    bool configured_{},available_{},seen_{},failed_{};
    std::array<uint32_t,64> completed_{};
    std::array<bool,64> valid_{};
    bool fail() noexcept;
public:
    bool initialize(ReflexApi);
    bool available()const noexcept{return available_&&!failed_;}
    bool active()const noexcept{return token_!=nullptr;}
    uint32_t pingMessage()const noexcept{return available()?message_:0;}
    bool configure(sl::ReflexMode);
    // Must be called at verified sleep location, before simulation/input.
    bool begin(uint32_t frame,bool verifiedBoundary);
    // Serial simulation start/end, render submit start/end, Present start/end.
    // A ping is accepted only when the host identifies the actual consuming frame.
    bool marker(uint32_t frame,sl::PCLMarker,bool verifiedBoundary);
    const sl::FrameToken* currentToken(uint32_t frame)const noexcept;
    void invalidate() noexcept;
    // Driver timestamps are not end-to-end PC latency. This specific metric
    // excludes input sampling and scanout/display; never label it PCL.
    bool readTiming(ReflexTiming&);
    bool stop();
};
}
