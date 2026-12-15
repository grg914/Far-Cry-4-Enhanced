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
struct NrPhotoControls {float white,detail,color;};
constexpr std::uint32_t nrPhotoPack(int white,int detail,int color) noexcept {
    return white>=0&&white<=4&&detail>=0&&detail<=4&&color>=0&&color<=4?
        std::uint32_t(white|(detail<<3)|(color<<6)):288u;
}
inline std::atomic<std::uint32_t> nrPhotoPreference{288u};
inline void setNrPhotoPreferences(int white,int detail,int color) noexcept {
    nrPhotoPreference.store(nrPhotoPack(white,detail,color),std::memory_order_relaxed);
}
inline std::uint32_t nrPhotoSnapshot() noexcept {return nrPhotoPreference.load(std::memory_order_relaxed);}
constexpr NrPhotoControls nrPhotoControls(std::uint32_t p=288u) noexcept {
    const unsigned w=p&7u,d=(p>>3)&7u,c=(p>>6)&7u;
    constexpr float whites[]{1.f,0.f,.5f,2.f,4.f};
    if(p>511u||w>4||d>4||c>4)return {1.f,1.f,1.f};
    return {whites[w],d*.25f,c*.25f};
}
constexpr bool nrTransferActive(bool photo,std::uint32_t p) noexcept {
    const auto c=nrPhotoControls(p);return !photo||c.detail>0.f||c.color>0.f;
}
// The Moteur scene is already display-referred, not a verified linear
// HDR source. Never silently apply the HDR encoder to that route.
// Pass 281: 0 = Auto (photometric proxy whenever the scene is HDR), 1 = force
// the old Classic input. Classic fed linear HDR straight to the model, which
// expects a display-referred frame: the 2026-12-15 trials saw no change.
constexpr bool nrPhotometricAllowed(int requested,bool ldr) noexcept {return requested==0&&!ldr;}
constexpr unsigned nrModelPresetValue(int requested,bool photo) noexcept {return photo&&requested>=0&&requested<=2?unsigned(requested):0u;}
constexpr bool nrDeferredPreAllowed(int requested,bool photo,bool post) noexcept {return requested==1&&photo&&!post;}
constexpr unsigned nrPassCount(int requested,bool photo) noexcept {return photo&&requested==1?2u:1u;}
constexpr bool nrReducedPostAllowed(int requested,bool photo,bool post) noexcept {return requested==1&&photo&&post;}
constexpr bool nrReducedExtent(unsigned w,unsigned h,unsigned ow,unsigned oh) noexcept {
    return w&&h&&ow>w&&oh>h&&ow<=16384&&oh<=16384&&ow<=2ull*w&&oh<=2ull*h;
}
}
