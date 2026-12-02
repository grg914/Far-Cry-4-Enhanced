#include "txaa_evidence.hpp"
namespace fc4 {
TxaaMode txaaMode(uint32_t m,bool exact) noexcept {
    using R=TxaaRole;
    if(!exact||m>11)return {};
    if(m<4)return {true,0,R::unused,R::unused,R::unused,false};
    if(m<6)return {true,0,R::unused,m==4?R::depth_candidate:R::motion_candidate,R::unused,false};
    if(m<8)return {true,m==6?2u:4u,R::color_candidate,R::unused,R::unused,false};
    return {true,(m%2)?4u:2u,R::color_candidate,m<10?R::depth_candidate:R::motion_candidate,R::reprojected_candidate,true};
}
TxaaEvidence checkTxaaViews(uint32_t m,bool exact,const ObservedView& dst,const ObservedView& a,const ObservedView& b,const ObservedView& c) noexcept {
    using E=TxaaEvidence;using R=TxaaRole;
    auto mode=txaaMode(m,exact);if(!mode.known)return E::unknown_build_or_mode;
    auto valid=[](const ObservedView& v,uint32_t samples){return v.present&&v.width&&v.height&&v.samples==samples;};
    if(!valid(dst,1))return E::missing_or_incompatible_views;
    if(mode.t0!=R::unused&&(!valid(a,mode.samples)||a.width!=dst.width||a.height!=dst.height))return E::missing_or_incompatible_views;
    if(mode.t1!=R::unused&&!valid(b,1))return E::missing_or_incompatible_views;
    if(mode.t2!=R::unused&&!valid(c,1))return E::missing_or_incompatible_views;
    // Even matching resources may be debug targets, not a valid DLSS frame.
    return E::matching_candidates;
}
}
