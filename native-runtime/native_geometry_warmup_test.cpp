#include "native_geometry_warmup.hpp"
#include "private_terminal_passthrough.hpp"
#include "../private-ngx/ngx_call_gate.hpp"
#include <cstdio>
#include <initializer_list>
using fc4native::NativeGeometryWarmup;
int main(){
    // Exhaust the independent terminal inputs, including an unshifted
    // session with permanent suspension. Preserve native-only warmup on
    // the all-clear case (temporary outstanding queries are not loss).
    for(unsigned mask=0;mask<32;++mask){
        const bool terminal=fc4native::prototypeTerminalRequired(mask&1u,mask&2u,mask&4u,mask&8u,(mask&16u)?16u:0u);
        if(terminal!=(mask!=0))return 90;
        fc4native::PrivateTerminalPassthrough latch;
        if(latch.latchAfterBoundary(false,terminal,true)||latch.bypass())return 91;
        if(latch.latchAfterBoundary(true,terminal,false)||latch.bypass())return 92;
        if(latch.latchAfterBoundary(true,terminal,true)!=terminal||latch.bypass()!=terminal)return 93;
        if(latch.latchAfterBoundary(true,false,true)||latch.bypass()!=terminal)return 94;
    }
    NativeGeometryWarmup w;
    for(unsigned i=0;i<w.required;++i){
        w.present(true,false);
        if(w.armed()!=(i+1==w.required)||w.streak()!=i+1)return 1;
    }
    for(unsigned i=0;i<100;++i){w.present(true,true);if(!w.armed()||w.streak()!=w.required)return 2;}
    w.present(false,true);if(w.armed()||w.streak())return 3;
    for(unsigned i=0;i<100;++i){
        w.present(true,false);if(w.armed())return 4;
        w.present(false,false);if(w.streak())return 5;
    }
    for(unsigned i=0;i<w.required-1;++i)w.present(true,false);
    w.present(true,true);if(w.armed()||w.streak())return 6;
    for(unsigned i=0;i<w.required;++i)w.present(true,false);
    if(!w.armed())return 7;
    w.present(true,false);if(w.armed()||w.streak())return 8;
    for(unsigned i=0;i<w.required-1;++i)w.presentViewport(true,true,false);
    w.presentViewport(true,false,false);if(w.armed()||w.streak())return 9;
    for(unsigned i=0;i<w.required-1;++i)w.presentViewport(true,true,false);
    w.presentViewport(false,true,false);if(w.armed()||w.streak())return 10;
    for(unsigned i=0;i<w.required;++i)w.presentViewport(true,true,false);
    if(!w.armed())return 11;
    w.presentViewport(true,false,true);if(!w.armed())return 12;
    w.presentViewport(true,true,false);if(w.armed()||w.streak())return 13;
    w.presentViewport(true,true,true);if(w.armed()||w.streak())return 14;
    w.followJitterOnly(true);if(!w.armed()||w.streak())return 15;
    w.followJitterOnly(false);if(w.armed()||w.streak())return 16;
    w.present(true,false);w.reset();if(w.armed()||w.streak())return 17;
    // Exhaustively exercise the shared final-interval predicate. A newly
    // learned depth after Present is not proof of the previously selected depth.
    for(unsigned mask=0;mask<32;++mask){
        const bool exact=fc4native::nativeGeometryPublicationVerified((mask&1)!=0,(mask&2)!=0,(mask&4)!=0,
            (mask&8)!=0,(mask&16)!=0);
        if(exact!=(mask==27))return 18;
        NativeGeometryWarmup candidate;
        for(unsigned i=0;i<candidate.required;++i)candidate.present(true,false);
        candidate.present(exact,true);
        if(candidate.armed()!=exact||candidate.streak()!=(exact?candidate.required:0))return 19;
    }
    for(bool viewport:{false,true}){
        NativeGeometryWarmup trial;
        auto boundary=[&](bool covered,bool composed){trial.presentExperimental(covered,true,composed,viewport);};
        for(unsigned i=0;i<trial.required;++i)boundary(true,false);
        if(!trial.armed())return 20;
        // Native-only failure can still requalify.
        trial.noteExperimentalSubmission(false);boundary(false,false);
        if(trial.experimentalFailed()||trial.armed())return 21;
        for(unsigned i=0;i<trial.required;++i)boundary(true,false);
        if(!trial.armed())return 22;
        trial.noteExperimentalSubmission(true);trial.noteExperimentalSubmission(false);boundary(true,true);
        if(!trial.armed()||trial.experimentalFailed())return 23;
        // Earlier successful submission does not poison the next interval.
        boundary(false,false);
        if(trial.experimentalFailed()||trial.armed())return 24;
        for(unsigned i=0;i<trial.required;++i)boundary(true,false);
        trial.noteExperimentalSubmission(true);boundary(false,true);
        if(!trial.experimentalFailed()||trial.armed())return 25;
        for(unsigned i=0;i<100;++i)boundary(true,false);
        if(!trial.experimentalFailed()||trial.armed()||trial.streak())return 26;
        trial.followJitterOnly(true);if(trial.armed())return 27;
        trial.reset();
        for(unsigned i=0;i<trial.required;++i)boundary(true,false);
        trial.noteExperimentalSubmission(true);boundary(true,false);
        if(!trial.experimentalFailed()||trial.armed())return 28;
        trial.reset();if(trial.experimentalFailed())return 29;
    }
    // A query opened after composition must prevent history retention
    // even when the geometry was covered and composition already issued.
    // This cannot undo an already submitted raster or composition.
    for(unsigned mask=0;mask<3;++mask){
        NativeGeometryWarmup trial;
        for(unsigned i=0;i<trial.required;++i)trial.presentExperimental(true,false,false,false);
        if(!trial.armed())return 30;
        trial.noteExperimentalSubmission(true);
        const bool exact=fc4native::nativeGeometryPublicationVerified(true,true,false,(mask&1)!=0,(mask&2)!=0);
        trial.presentExperimental(exact,false,true,false);
        if(!trial.experimentalFailed()||trial.armed())return 31;
    }
    // No evidence before the original resize returns S_OK. Nonselected
    // and TEST calls never count; a failed selected call resets the run.
    fc4native::NativeResizeFallbackWitness resize;
    for(unsigned i=0;i<120;++i)if(resize.present(true,true,true))return 32;
    resize.returned(false);
    for(unsigned i=0;i<120;++i)if(resize.present(true,true,true))return 33;
    resize.returned(true);
    for(unsigned i=0;i<59;++i)if(resize.present(true,true,true))return 34;
    if(resize.present(true,false,true)||resize.present(true,true,false))return 35;
    for(unsigned i=0;i<59;++i)if(resize.present(true,true,true))return 36;
    if(!resize.present(true,true,true)||resize.present(true,true,true))return 37;
    resize.returned(true);
    if(resize.present(false,true,true))return 38;
    for(unsigned i=0;i<120;++i)if(resize.present(true,true,true))return 39;
    resize.returned(true);resize.reset();
    for(unsigned i=0;i<120;++i)if(resize.present(true,true,true))return 40;
    resize.temporalAttempt();resize.returned(true);
    if(resize.armed())return 41;
    for(unsigned i=0;i<120;++i)if(resize.present(true,true,true))return 42;
    resize.reset();resize.returned(true);
    for(unsigned i=0;i<59;++i)if(resize.present(true,true,true))return 43;
    resize.temporalAttempt();
    if(resize.armed()||resize.present(true,true,true))return 44;
    resize.reset();resize.returned(true);
    for(unsigned i=0;i<59;++i)if(resize.present(true,true,true))return 45;
    if(!resize.present(true,true,true))return 46;
    resize.temporalAttempt();resize.returned(true);
    if(resize.armed())return 47;
    for(unsigned mask=0;mask<8;++mask){
        fc4native::NativeTemporalCallWitness call;
        bool expected=true;
        for(unsigned i=0;i<3;++i){
            expected=expected&&((mask&(1u<<i))!=0);
            if(call.observe((mask&(1u<<i))!=0)!=expected)return 48;
        }
        if(call.observe(true)!=expected)return 49;
    }
    // A mutation during original Present cannot renew its witness when
    // the endpoint query state is clear. The next independent call can.
    for(bool mutation:{false,true})for(bool queryClear:{false,true}){
        fc4native::NativeTemporalCallWitness present;
        if(mutation)present.observe(false);
        const bool final=present.observe(queryClear);
        if(final!=(!mutation&&queryClear)||present.observe(true)!=final)return 50;
        const bool exact=fc4native::nativeGeometryPublicationVerified(true,true,false,true,final);
        NativeGeometryWarmup trial;
        for(unsigned i=0;i<trial.required;++i)trial.present(true,false);
        trial.noteExperimentalSubmission(true);
        trial.presentExperimental(exact,false,true,false);
        if(trial.armed()!=final||trial.experimentalFailed()==final)return 51;
        fc4native::NativeTemporalCallWitness next;
        if(!next.observe(true))return 52;
    }
    // Independent-device retention is conditional only inside the
    // instrumented private owner call. Exhaust all combinations.
    for(unsigned mask=0;mask<32;++mask){
        const bool independent=(mask&1)!=0, observed=(mask&2)!=0;
        const bool stable=(mask&4)!=0, before=(mask&8)!=0, after=(mask&16)!=0;
        const bool preserve=fc4native::nativeIndependentPresentPreserves(independent,observed,stable,before,after);
        if(preserve!=(independent&&(!observed||mask==31)))return 53;
    }
    for(bool issued:{false,true}){
        NativeGeometryWarmup trial;
        for(unsigned i=0;i<trial.required;++i)trial.present(true,false);
        trial.noteExperimentalSubmission(issued);
        fc4native::NativeTemporalCallWitness call;
        call.observe(false); // selected-context mutation during other-device Present
        if(fc4native::nativeIndependentPresentPreserves(true,true,true,true,call.observe(true)))return 54;
        trial.presentExperimental(false,false,false,false);
        if(trial.armed()||trial.experimentalFailed()!=issued)return 55;
    }
    // Exact equivalence to the prior conjunction, every combination,
    // and independent attribution of each missing prerequisite.
    for(unsigned mask=0;mask<2048;++mask){
        auto ok=[&](unsigned bit){return !(mask&(1u<<bit));};
        const auto actual=fc4native::diagnosticPublicationRefusals(ok(0),ok(1),ok(2),ok(3),ok(4),
            ok(5),ok(6),ok(7),ok(8),ok(9),ok(10));
        if(actual!=mask)return 56;
        NativeGeometryWarmup trial;
        for(unsigned i=0;i<trial.required;++i)trial.presentExperimental(actual==0,false,false,false);
        if(trial.armed()!=(mask==0))return 57;
        if(trial.streak()!=(mask==0?trial.required:0))return 58;
    }
    // The unmodified preceding frame is not a history proof. Exhaust
    // every mask and both independent endpoint/identity prerequisites.
    for(unsigned mask=0;mask<2048;++mask)
    for(bool endpoint:{false,true})for(bool stable:{false,true}){
        NativeGeometryWarmup trial;
        const bool route=fc4native::prototypeNativeArmReady(mask,endpoint,stable);
        const bool expected=endpoint&&stable&&(mask==0||mask==1||mask==64||mask==65);
        if(route!=expected)return 59;
        trial.presentPrototype(route,mask==0,false);
        if(trial.armed()!=expected||trial.streak()!=0)return 59;
        if(route){
            trial.noteExperimentalSubmission(true);
            trial.presentPrototype(true,false,true);
            if(trial.armed()||!trial.experimentalFailed())return 60;
            trial.presentPrototype(true,true,false);
            if(trial.armed())return 61;
        }
    }
    for(bool issued:{false,true})for(bool exact:{false,true})for(bool composed:{false,true}){
        NativeGeometryWarmup trial;
        trial.presentPrototype(true,false,false);
        trial.noteExperimentalSubmission(issued);
        trial.presentPrototype(true,exact,composed);
        if(trial.armed()!=(exact&&composed)||trial.experimentalFailed()!=(issued&&(!exact||!composed)))return 62;
    }
    // Owner's actual mask 65 can start an entirely new interval, but
    // cannot retain an already shifted interval or rearm after its failure.
    NativeGeometryWarmup observed65;
    observed65.presentPrototype(fc4native::prototypeNativeArmReady(65,true,true),false,false);
    if(!observed65.armed()||observed65.streak())return 63;
    observed65.noteExperimentalSubmission(true);
    observed65.presentPrototype(fc4native::prototypeNativeArmReady(65,true,true),false,true);
    if(observed65.armed()||!observed65.experimentalFailed())return 64;
    observed65.presentPrototype(true,true,false);
    if(observed65.armed())return 65;
    NativeGeometryWarmup completed;
    completed.presentPrototype(fc4native::prototypeNativeArmReady(65,true,true),false,false);
    completed.noteExperimentalSubmission(true);
    completed.presentPrototype(true,true,true);
    if(!completed.armed()||completed.experimentalFailed())return 66;
    // Exact retry backoff: failures are isolated at the boundary, only
    // eligible native frames count, no same-frame retry, hard cap.
    NativeGeometryWarmup retry;
    retry.presentPrototype(true,false,false);
    for(unsigned n=0;n<retry.prototypeMaxRetries;++n){
        retry.noteExperimentalSubmission(true);
        retry.presentPrototype(true,false,false,true);
        const unsigned wait=8u<<n;
        if(retry.armed()||retry.experimentalFailed()||retry.prototypeCooldown()!=wait||
           retry.prototypeRetries()!=n+1||retry.prototypeAborts()!=n+1)return 67;
        for(unsigned k=0;k<wait;++k){
            retry.presentPrototype(false,false,false,true);
            if(retry.prototypeCooldown()!=wait-k||retry.armed())return 68;
            retry.presentPrototype(true,false,false,true);
            if(retry.armed()!=(k+1==wait))return 69;
        }
    }
    retry.noteExperimentalSubmission(true);retry.presentPrototype(true,false,false,true);
    if(!retry.experimentalFailed()||retry.armed()||retry.prototypeAborts()!=7||retry.prototypeRetries()!=6)return 70;
    for(unsigned k=0;k<512;++k)retry.presentPrototype(true,false,false,true);
    if(retry.armed())return 71;
    retry.reset();retry.presentPrototype(true,false,false);
    retry.noteExperimentalSubmission(true);retry.notePrototypeComposeAttempt();
    retry.presentPrototype(true,false,false,true);
    if(!retry.experimentalFailed()||retry.prototypeRetries())return 72;
    retry.reset();retry.presentPrototype(true,false,false);
    retry.noteExperimentalSubmission(true);retry.presentPrototype(false,false,false,true);
    if(!retry.experimentalFailed()||retry.prototypeRetries())return 73;
    retry.reset();retry.presentPrototype(true,false,false);
    retry.noteExperimentalSubmission(true);retry.presentPrototype(true,false,false,true);
    for(unsigned k=0;k<8;++k)retry.presentPrototype(true,false,false,true);
    for(unsigned k=0;k<retry.prototypeRecoverySuccesses;++k){
        retry.noteExperimentalSubmission(true);retry.notePrototypeComposeAttempt();retry.presentPrototype(true,true,true,true);
    }
    retry.noteExperimentalSubmission(true);retry.presentPrototype(true,false,false,true);
    if(retry.prototypeCooldown()!=8||retry.prototypeRetries()!=2||retry.prototypeAborts()!=2)return 74;
    using Tail=fc4native::PrototypePresentTailWitness;
    for(unsigned first=0;first<9;++first)for(unsigned second=0;second<9;++second){
        Tail tail;tail.observe(first);tail.observe(second);
        const bool expected=(first==Tail::shaderBinding||first==Tail::bufferUpload||first==Tail::nonImage)&&
            (second==Tail::shaderBinding||second==Tail::bufferUpload||second==Tail::nonImage);
        if(tail.safe()!=expected)return 75;
        tail.observe(Tail::other);tail.observe(Tail::shaderBinding);
        if(tail.safe())return 76;
    }
    Tail empty;if(!empty.safe()||empty.mask())return 77;
    Tail operations;
    operations.observe(Tail::shaderBinding,Tail::opShader);
    operations.observe(Tail::nonImage,Tail::opCopyResource);
    operations.observe(Tail::other,Tail::opDraw);
    operations.observe(Tail::bufferUpload,Tail::opMap);
    operations.observe(Tail::other,Tail::opExecute);
    if(operations.safe()||operations.operations()!=(Tail::opShader|Tail::opCopyResource|Tail::opDraw|Tail::opMap|Tail::opExecute)||
       operations.unsafeOperations()!=(Tail::opDraw|Tail::opExecute))return 78;
    Tail nativeTail;
    nativeTail.observe(Tail::shaderBinding,Tail::opShader);
    nativeTail.observe(Tail::nativeOffscreen,Tail::opDraw);
    if(!nativeTail.safe()||nativeTail.mask()!=(Tail::shaderBinding|Tail::nativeOffscreen)||
       nativeTail.unsafeOperations())return 79;
    nativeTail.observe(Tail::nativeOffscreen,Tail::opDispatch);
    if(nativeTail.safe()||nativeTail.unsafeOperations()!=Tail::opDispatch)return 80;
    Tail dxgi;dxgi.observe(Tail::shaderBinding,Tail::opShader);dxgi.observe(Tail::nativeDxgi,Tail::opDraw);
    if(!dxgi.safe()||dxgi.recoverableUnjoined()||dxgi.unsafeOperations())return 81;
    dxgi.observe(Tail::nativeDxgi,Tail::opDraw);
    if(dxgi.safe()||dxgi.recoverableUnjoined())return 82;
    Tail missed;missed.observe(Tail::shaderBinding,Tail::opShader);missed.observe(Tail::nativeDxgiUnjoined,Tail::opDraw);
    if(missed.safe()||!missed.recoverableUnjoined()||missed.unsafeOperations()!=Tail::opDraw)return 83;
    missed.observe(Tail::other,Tail::opUpdate);
    if(missed.safe()||missed.recoverableUnjoined())return 84;
    // Completed-but-unjoined DXGI only: every retry is on a new native
    // interval; no exact publication or failed history counted.
    NativeGeometryWarmup post;post.presentPrototype(true,false,false);
    for(unsigned n=0;n<post.prototypeMaxRetries;++n){
        post.noteExperimentalSubmission(true);post.notePrototypeComposeAttempt();
        post.presentPrototype(true,false,true,false,true);
        const unsigned wait=8u<<n;
        if(post.armed()||post.experimentalFailed()||post.prototypeCooldown()!=wait||post.prototypeRetries()!=n+1)return 85;
        for(unsigned k=0;k<wait;++k){
            post.presentPrototype(false,false,false);
            if(post.prototypeCooldown()!=wait-k)return 86;
            post.presentPrototype(true,false,false);
        }
        if(!post.armed())return 87;
    }
    post.noteExperimentalSubmission(true);post.notePrototypeComposeAttempt();post.presentPrototype(true,false,true,false,true);
    if(!post.experimentalFailed()||post.armed()||post.prototypeRetries()!=6)return 88;
    for(bool attempted:{false,true})for(bool composed:{false,true})for(bool route:{false,true}){
        NativeGeometryWarmup check;check.presentPrototype(true,false,false);check.noteExperimentalSubmission(true);
        if(attempted)check.notePrototypeComposeAttempt();
        check.presentPrototype(route,false,composed,false,true);
        if((check.prototypeRetries()!=0)!=(attempted&&composed&&route))return 89;
    }
    NativeGeometryWarmup sustained;sustained.presentPrototype(true,false,false);
    for(unsigned n=0;n<600;++n){
        sustained.noteExperimentalSubmission(true);sustained.notePrototypeComposeAttempt();
        sustained.presentPrototype(true,true,true);
        if(!sustained.armed()||sustained.experimentalFailed())return 90;
    }
    // Actual gate used by the SDK backend and host lifecycle. Model the
    // independent save/evaluation/restore/publish callback boundaries.
    for(unsigned cancelAt=0;cancelAt<5;++cancelAt){
        fc4::NgxCallGate gate;
        unsigned saves=0,restores=0,evaluations=0,publishes=0;
        bool history=false;
        {
            fc4::NgxCallGate::Scope outer(gate);
            if(!outer||!gate.busy()||gate.cancelled())return 91;
            auto nested=[&](){fc4::NgxCallGate::Scope attempt(gate);return !attempt&&gate.busy();};
            if(!nested())return 92;
            if(cancelAt==1)gate.invalidate();
            if(!gate.cancelled()){
                ++saves;if(cancelAt==2)gate.invalidate();
                if(!gate.cancelled()){++evaluations;if(cancelAt==3)gate.invalidate();}
                ++restores;
            }
            if(!gate.cancelled()){
                ++publishes;if(cancelAt==4)gate.invalidate();
                history=!gate.cancelled();
            }
            if(!nested()||gate.cancelled()!=(cancelAt!=0))return 93;
        }
        if(gate.busy()||gate.cancelled()||saves!=restores||
           evaluations!=unsigned(cancelAt==0||cancelAt>=3)||
           publishes!=unsigned(cancelAt==0||cancelAt==4)||history!=(cancelAt==0))return 94;
        fc4::NgxCallGate::Scope next(gate);
        if(!next||gate.cancelled())return 95;
    }
    std::puts("native_geometry_warmup: all fixtures passed");
}
