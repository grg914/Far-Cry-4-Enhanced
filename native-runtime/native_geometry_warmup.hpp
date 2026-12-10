#pragma once
namespace fc4native {
// Shared final-interval proof for functional rearming and history retention.
constexpr bool nativeGeometryPublicationVerified(bool coveredPublication,bool selectedDepthMatched,bool rejected,
    bool queryClearBeforePresent,bool queryClearAfterPresent) noexcept {
    return coveredPublication&&selectedDepthMatched&&!rejected&&queryClearBeforePresent&&queryClearAfterPresent;
}
// Exact private partial-raster publication predicate, with independently
// attributable failures. No bit may be ignored when admitting an interval.
constexpr unsigned diagnosticPublicationRefusals(bool rasterReady,bool nextGeometryReady,bool publicationReady,
    bool nextDepthReady,bool selectedDepthMatched,bool queryClearBefore,bool finalWitness,
    bool eligible,bool presentSucceeded,bool conflictFree,bool resizeClear) noexcept {
    return (!rasterReady?1u:0u)|(!nextGeometryReady?2u:0u)|(!publicationReady?4u:0u)|
        (!nextDepthReady?8u:0u)|(!selectedDepthMatched?16u:0u)|(!queryClearBefore?32u:0u)|
        (!finalWitness?64u:0u)|(!eligible?128u:0u)|(!presentSucceeded?256u:0u)|
        (!conflictFree?512u:0u)|(!resizeClear?1024u:0u);
}
// Initial prototype arming authorizes a NEW interval, not the preceding
// native image or its temporal history. Only the previous raster seal and
// across-Present witness may be absent; both query endpoints must be clear
// and the selected chain must remain stable. Shifted-frame proof is unchanged.
constexpr bool prototypeNativeArmReady(unsigned mask,bool queryClearAtReturn,bool stableSelected) noexcept {
    return queryClearAtReturn&&stableSelected&&(mask&~(1u|64u))==0;
}
// A different DXGI device is ordinarily not a selected interval boundary.
// But a reentrant observed call on the selected context invalidates that
// inference in the scoped private owner route. Outside that route retain
// the legacy device-identity behavior; no cross-thread proof is implied.
constexpr bool nativeIndependentPresentPreserves(bool independent,bool observedPrivateOwner,
    bool stableSelected,bool queryClearBefore,bool finalWitness) noexcept {
    return independent&&(!observedPrivateOwner||(stableSelected&&queryClearBefore&&finalWitness));
}
// Do not renew an invalid observation within the same temporal call.
class NativeTemporalCallWitness {
    bool valid_{true};
public:
    bool observe(bool safe) noexcept {valid_=valid_&&safe;return valid_;}
    bool valid() const noexcept {return valid_;}
};
// Prototype-only selected, completed native compose/blit tail. State binds
// and positively proven non-image operations cannot directly alter the
// joined image. Unproven draws, dispatches, texture writes, opaque execution
// and unknown observations poison it. The all-mutation witness is independent.
class PrototypePresentTailWitness {
    unsigned mask_{},operations_{},unsafeOperations_{},dxgiDraws_{};
public:
    enum : unsigned { shaderBinding=1u, bufferUpload=2u, other=4u, nonImage=8u, nativeOffscreen=16u, nativeDxgi=32u, nativeDxgiUnjoined=64u };
    enum : unsigned {
        opUnknown=1u,opShader=2u,opDraw=4u,opDispatch=8u,opIndirect=16u,
        opMap=32u,opUnmap=64u,opCopyRegion=128u,opCopyResource=256u,
        opUpdate=512u,opCopyRegion1=1024u,opUpdate1=2048u,opDiscard=4096u,
        opExecute=8192u,opViewWrite=16384u,opClearDepth=32768u,opResolve=65536u
    };
    void observe(unsigned kind,unsigned operation=opUnknown) noexcept {
        const bool dxgi=kind==nativeDxgi||kind==nativeDxgiUnjoined;
        const bool exactDxgi=dxgi&&operation==opDraw&&++dxgiDraws_==1;
        const bool unjoined=exactDxgi&&kind==nativeDxgiUnjoined;
        const bool safeKind=kind==shaderBinding||kind==bufferUpload||kind==nonImage||
            (kind==nativeOffscreen&&operation==opDraw)||(exactDxgi&&kind==nativeDxgi);
        mask_|=(safeKind||unjoined)?kind:other;
        operations_|=operation;
        if(!safeKind)unsafeOperations_|=operation;
    }
    unsigned mask() const noexcept{return mask_;}
    unsigned operations() const noexcept{return operations_;}
    unsigned unsafeOperations() const noexcept{return unsafeOperations_;}
    bool safe() const noexcept{return (mask_&(other|nativeDxgiUnjoined))==0;}
    bool recoverableUnjoined() const noexcept {
        return dxgiDraws_==1&&(mask_&nativeDxgiUnjoined)&&!(mask_&(other|nativeDxgi|nativeOffscreen))&&
            unsafeOperations_==opDraw;
    }
};
// Diagnostic-only, render-owner witness. A successful resize must return
// before any subsequent selected ordinary Present counts. This is not a
// pixel-quality, GPU-idle, or post-resize resource lifetime proof.
class NativeResizeFallbackWitness {
    unsigned streak_{};
    bool armed_{},activity_{};
public:
    static constexpr unsigned required=60;
    bool armed() const noexcept {return armed_;}
    void returned(bool accepted) noexcept {armed_=accepted&&!activity_;streak_=0;}
    // Latch an observed intervention even after the 60-Present marker.
    // Never clear this with another successful return or interval.
    void temporalAttempt() noexcept {activity_=true;armed_=false;}
    void reset() noexcept {activity_=false;returned(false);}
    bool present(bool stable,bool selectedOrdinary,bool succeeded) noexcept {
        if(!armed_)return false;
        if(!stable){armed_=false;return false;}
        if(!selectedOrdinary)return false;
        if(!succeeded){streak_=0;return false;}
        if(++streak_!=required)return false;
        armed_=false;
        return true;
    }
};
// Render-owner only. Every qualifying native interval must have completed
// an actual selected Present, exact coverage and selected main-depth join.
// No grace period on failure. This is a liveness filter, not admission.
class NativeGeometryWarmup {
    unsigned streak_{};
    bool armed_{},experimentalIssued_{},experimentalFailed_{};
    bool prototypeComposeAttempted_{};
    unsigned prototypeCooldown_{},prototypeConsecutive_{},prototypeSuccessStreak_{},prototypeRetries_{},prototypeAborts_{};
    void disarm() noexcept {streak_=0;armed_=false;}
    void advance(bool covered,bool nativeProof,bool composed) noexcept {
        if(experimentalFailed_||!covered||(armed_?!composed:!nativeProof)){disarm();return;}
        if(armed_)return;
        if(streak_<required)++streak_;
        armed_=streak_==required;
    }
public:
    // Conservative initial and recovery threshold. Not measured in game.
    static constexpr unsigned required=8;
    bool armed()const noexcept{return armed_;}
    unsigned streak()const noexcept{return streak_;}
    void reset()noexcept{disarm();experimentalIssued_=experimentalFailed_=prototypeComposeAttempted_=false;
        prototypeCooldown_=prototypeConsecutive_=prototypeSuccessStreak_=prototypeRetries_=prototypeAborts_=0;}
    static constexpr unsigned prototypeMaxRetries=6,prototypeRecoverySuccesses=8;
    unsigned prototypeCooldown()const noexcept{return prototypeCooldown_;}
    unsigned prototypeRetries()const noexcept{return prototypeRetries_;}
    unsigned prototypeAborts()const noexcept{return prototypeAborts_;}
    void notePrototypeComposeAttempt()noexcept{prototypeComposeAttempted_=true;}
    bool experimentalFailed()const noexcept{return experimentalFailed_;}
    // Track actual invocation of the synchronous original draw, not only
    // successful admission/counters. An inconsistent issued draw can
    // already have changed the raster and cannot be rolled back.
    void noteExperimentalSubmission(bool issued) noexcept {
        experimentalIssued_=experimentalIssued_||issued;
    }
    void presentExperimental(bool covered,bool evaluated,bool composed,bool viewport) noexcept {
        if(experimentalIssued_&&(!covered||!composed))experimentalFailed_=true;
        experimentalIssued_=false;
        if(viewport)presentViewport(covered,evaluated,composed);
        else present(covered,composed);
    }
    // Prototype only: replace the eight native raster preflight joins
    // with one native route/depth Present boundary. The preceding native
    // frame need not prove its across-Present witness; no history or raster
    // coverage is inferred. Every shifted interval still fails closed.
    // A classified pre-compose failure or a completed, positively known
    // unjoined DXGI conversion may schedule a NEW interval. The caller
    // discards history and must attest the safe selected boundary.
    // Never retry incomplete compose, unknown writes or failed boundary.
    void presentPrototype(bool nativeRouteReady,bool exactPublication,bool composed,bool recoverable=false,
        bool recoverablePostCompose=false) noexcept {
        const bool issued=experimentalIssued_,attempted=prototypeComposeAttempted_;
        experimentalIssued_=prototypeComposeAttempted_=false;
        streak_=0;
        if(experimentalFailed_){disarm();return;}
        if(issued&&(!exactPublication||!composed)){
            if(prototypeAborts_!=~0u)++prototypeAborts_;
            prototypeSuccessStreak_=0;disarm();
            const bool retryBefore=recoverable&&!attempted&&!composed;
            const bool retryAfter=recoverablePostCompose&&attempted&&composed&&!exactPublication;
            if(nativeRouteReady&&(retryBefore||retryAfter)&&prototypeConsecutive_<prototypeMaxRetries){
                prototypeCooldown_=8u<<prototypeConsecutive_;
                ++prototypeConsecutive_;
                if(prototypeRetries_!=~0u)++prototypeRetries_;
            }else{experimentalFailed_=true;prototypeCooldown_=0;}
            return;
        }
        if(prototypeCooldown_){
            // Only successful qualifying native selected boundaries count.
            if(!nativeRouteReady||composed)return;
            if(--prototypeCooldown_==0)armed_=true;
            return;
        }
        if(armed_){
            if(!exactPublication||!composed){prototypeSuccessStreak_=0;disarm();}
            else if(++prototypeSuccessStreak_>=prototypeRecoverySuccesses){
                prototypeConsecutive_=0;prototypeSuccessStreak_=0;
            }
            return;
        }
        if(nativeRouteReady&&!composed)armed_=true;
    }
    void present(bool coveredPublication,bool composed)noexcept{
        // Native projection preflight never composes a replacement.
        advance(coveredPublication,!composed,composed);
    }
    void presentViewport(bool coveredPublication,bool evaluated,bool composed)noexcept{
        // An isolated unmodified evaluation is needed on EACH qualifying
        // viewport preflight. Never count a replacement as native proof.
        advance(coveredPublication,evaluated&&!composed,composed);
    }
    // Only the disjoint diagnostic route invokes this, with its independent
    // 600-frame gate. Do not impose the functional threshold a second time.
    void followJitterOnly(bool armed)noexcept{
        streak_=0;armed_=armed&&!experimentalFailed_;
    }
};
}
