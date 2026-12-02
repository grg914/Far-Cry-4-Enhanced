#include "temporal_registry.hpp"
#include <cassert>
using namespace fc4;
int main(){
    assert(!findTemporalShader("unknown"));
    assert(!findTemporalShader("0000000000000000000000000000000000000000000000000000000000000000"));
    auto s=findTemporalShader("f9519cc7073ab6fb068c52230172ca7ca11c31bd0a213346e4bbffafcd80f3a3");
    assert(s&&s->motion==0&&s->motionHistory==1&&s->color==2&&s->colorHistory==3&&s->accumulation==-1&&s->constants==-1);
    TemporalObservation o{};assert(assessTemporalObservation(nullptr,o)==ObservationStatus::UnknownShader);
    assert(assessTemporalObservation(s,o)==ObservationStatus::MissingResource);
    for(int i=0;i<4;++i)o.textures[i]={2560,1440,1,10,true};
    assert(assessTemporalObservation(s,o)==ObservationStatus::CandidateOnly);
    o.textures[0].samples=2;assert(assessTemporalObservation(s,o)==ObservationStatus::IncompatibleResource);o.textures[0].samples=1;
    o.textures[1].width=1280;assert(assessTemporalObservation(s,o)==ObservationStatus::IncompatibleResource);o.textures[1].width=2560;
    TemporalSlots extra{0,1,2,3,4,0};assert(assessTemporalObservation(&extra,o)==ObservationStatus::MissingResource);
    o.textures[4]=o.textures[0];assert(assessTemporalObservation(&extra,o)==ObservationStatus::MissingResource);o.constantBytes=96;assert(assessTemporalObservation(&extra,o)==ObservationStatus::IncompatibleResource);o.constantBytes=112;
    assert(assessTemporalObservation(&extra,o)==ObservationStatus::CandidateOnly);
    assert(!temporalActivationAllowed());
}
