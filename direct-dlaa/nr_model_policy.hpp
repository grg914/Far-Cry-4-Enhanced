#pragma once
#include <atomic>
#include <cstdint>
namespace fc4direct {
struct NrModelTuning {float intensity,structure,tone,skin;};
constexpr std::uint32_t nrModelPack(int intensity,int structure,int tone,int skin) noexcept {
    return intensity>=0&&intensity<=4&&structure>=0&&structure<=4&&tone>=0&&tone<=4&&skin>=0&&skin<=5?
        std::uint32_t(intensity|(structure<<3)|(tone<<6)|(skin<<9)):36u;
}
inline std::atomic<std::uint32_t> nrModelPreference{36u};
inline void setNrModelPreferences(int intensity,int structure,int tone,int skin) noexcept {
    nrModelPreference.store(nrModelPack(intensity,structure,tone,skin),std::memory_order_relaxed);
}
inline std::uint32_t nrModelSnapshot() noexcept {return nrModelPreference.load(std::memory_order_relaxed);}
constexpr NrModelTuning nrModelTuning(std::uint32_t p=36u) noexcept {
    const auto i=p&7u,s=(p>>3)&7u,t=(p>>6)&7u,k=(p>>9)&7u;
    if(p>4095u||i>4||s>4||t>4||k>5)return {1.f,1.f,0.f,-1.f};
    return {float(i)*.25f,float(s)*.25f,float(t)*.25f,k?float(k-1)*.25f:-1.f};
}
// The Moteur scene is already display-referred, not a verified linear
// HDR source. Never silently apply the HDR encoder to that route.
constexpr bool nrPhotometricAllowed(int requested,bool ldr) noexcept {return requested==1&&!ldr;}
}
