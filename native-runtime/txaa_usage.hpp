#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace fc4native {
// Exact hashes from audit/txaa-modes.json, diagnostic mode identifiers only.
inline constexpr std::array<std::string_view,12> txaaDigests{
    "02c2635b7292536a48de2a758abe99a35ef460581d82700ebe00f587343e29be",
    "90f95ea2ee8a950f72e6426c44e5b6abcb5908a80c1b5b891e8fdddc1466dd62",
    "8bcd9d034afadc64427154eb21cac41c9b97da6095bf74489eb6dc07bd8d8f8f",
    "67aea2071a0f90e9342912d18d6420a8dab7f794c6e0da62d701f98d15078580",
    "82df0b222695cd05304db2cfe9d76dda68228b68fc0db99bec930e6b29725a27",
    "8c011b632a9c3e4239f7b4ada68e92cd62307e14bdaa0f1de9ce39b9b90d1b2a",
    "9b009d2983a436dc96e0193cbaa7f4723066e62937e37139654c8734d24356e6",
    "92aec1f114a6f54785821e9dae8caff0e531ca5bb2cf7f6e718fd4e9e55b055b",
    "3ab3b4ccd9fff8def5bac829cfa75788ee6c1d5e63a9625b31fd9db943e75962",
    "ecd4f1ac372ef5105a9722de3950fc18347e011dae5dc4945c78b7756f90620a",
    "af4cd71de72d1fe316abd306930399a65ca29d51497e32e428de565d09be1a00",
    "f42eecb8844eab51dd06d2a11288dcfa243a890cf47474be8f44deee90783ba2"
};
inline int txaaModeFromDigest(std::string_view sha) noexcept {
    for(unsigned i=0;i<txaaDigests.size();++i)if(sha==txaaDigests[i])return static_cast<int>(i);
    return -1;
}
// Render-owner thread only. No heap allocation or GPU access.
template<std::size_t N,uint32_t Budget> class BindingUsage {
    std::array<uint32_t,N> binds_{},draws_{};
    uint32_t episodes_{};
    int pending_{-1};
public:
    static constexpr uint32_t budget=Budget;
    bool canBind() const noexcept{return episodes_<budget;}
    bool pending() const noexcept{return pending_>=0;}
    void cancel() noexcept{pending_=-1;}
    void bind(int mode) noexcept{
        cancel();
        if(!canBind())return;
        ++episodes_;
        if(mode>=0&&static_cast<std::size_t>(mode)<N){++binds_[mode];pending_=mode;}
    }
    void draw(bool actualShaderMatches) noexcept{
        if(pending_>=0&&actualShaderMatches)++draws_[pending_];
        cancel();
    }
    uint32_t episodes() const noexcept{return episodes_;}
    uint32_t binds(unsigned mode) const noexcept{return mode<N?binds_[mode]:0;}
    uint32_t draws(unsigned mode) const noexcept{return mode<N?draws_[mode]:0;}
};
using TxaaUsage=BindingUsage<12,100000>;
// Exact-build DXBC declarations: 0-3 resource-free; 4-7 partial inputs;
// 8-11 three texture inputs (temporal candidates, not verified semantics).
// Keep the existing total eight-stack cap, reserve four for the latter
// class. A repeated resource-free draw must not starve resource candidates.
class TxaaStackBudget {
    std::array<unsigned,3> used_{};
public:
    static constexpr unsigned maxSamples=8;
    bool take(unsigned mode) noexcept {
        if(mode>=12)return false;
        const unsigned group=mode/4;
        const unsigned limit=group==2?4:2;
        if(used_[group]>=limit)return false;
        ++used_[group];return true;
    }
};
// One-shot user marker, polled only on successful selected-chain Presents.
// No budget consumed before the marker, no coupling to frame capture.
class TxaaGameplayGate {
    unsigned countdown_{};
    bool armed_{};
public:
    bool pollDue() noexcept {
        if(armed_)return false;
        if(countdown_){--countdown_;return false;}
        countdown_=29;return true;
    }
    void arm() noexcept {armed_=true;}
    bool armed() const noexcept{return armed_;}
};
// Eight snapshots per diagnostic chain epoch (at most five epochs).
// Shader/bind/draw counters remain cumulative, not frame-local evidence.
class TxaaCoverageSchedule {
    static constexpr std::array<unsigned,8> points{1,30,120,600,1800,3600,7200,14400};
    unsigned presents_{},next_{},epoch_{};
public:
    bool tick(unsigned epoch=0) noexcept {
        if(epoch>4||epoch<epoch_)return false;
        if(epoch!=epoch_){epoch_=epoch;presents_=next_=0;}
        if(next_==points.size())return false;
        ++presents_;
        if(presents_!=points[next_])return false;
        ++next_;return true;
    }
    unsigned presents() const noexcept{return presents_;}
};
}
