#include "temporal_registry.hpp"
#include <algorithm>
namespace fc4 {
namespace {
struct Entry { std::string_view digest; TemporalSlots slots; };
constexpr Entry entries[]{
#include "temporal_registry.inc"
};
}
const TemporalSlots* findTemporalShader(std::string_view digest) noexcept {
    if(digest.size()!=64)return nullptr;
    auto it=std::lower_bound(std::begin(entries),std::end(entries),digest,[](const Entry& e,std::string_view key){return e.digest<key;});
    return it!=std::end(entries)&&it->digest==digest?&it->slots:nullptr;
}
const TemporalSlots* findPartialTemporalShader(std::string_view digest) noexcept {
    // Audited RDEF in original shadersobj key bc2fe2af8d2a1d24.
    static constexpr TemporalSlots partial{0,-1,1,-1,2,0};
    return digest=="91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20"?&partial:nullptr;
}
ObservationStatus assessTemporalObservation(const TemporalSlots* s,const TemporalObservation& o) noexcept {
    if(!s)return ObservationStatus::UnknownShader;
    if(s->motion<0||s->motionHistory<0||s->color<0||s->colorHistory<0)return ObservationStatus::MissingResource;
    const int count=s->accumulation>=0?5:4;
    for(int i=0;i<count;++i){auto& t=o.textures[i];if(!t.present)return ObservationStatus::MissingResource;if(!t.width||!t.height||t.samples!=1||!t.format)return ObservationStatus::IncompatibleResource;}
    if(s->constants>=0&&!o.constantBytes)return ObservationStatus::MissingResource;
    if(s->constants>=0&&o.constantBytes<112)return ObservationStatus::IncompatibleResource;
    // Reject dimension changes for a conservative candidate report, not a game compatibility assertion.
    for(int i=1;i<count;++i)if(o.textures[i].width!=o.textures[0].width||o.textures[i].height!=o.textures[0].height)return ObservationStatus::IncompatibleResource;
    return ObservationStatus::CandidateOnly;
}
}
