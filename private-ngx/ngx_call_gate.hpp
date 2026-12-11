#pragma once
namespace fc4 {
// Same-owner synchronous call gate. The external graphics owner contract
// still excludes concurrent access; never wait, acquire a mutex or stop SDK
// work from a nested callback. Cancellation is sticky for the active call.
class NgxCallGate {
    bool busy_{},cancelled_{};
public:
    bool busy() const noexcept{return busy_;}
    bool cancelled() const noexcept{return cancelled_;}
    void invalidate() noexcept {if(busy_)cancelled_=true;}
    class Scope {
        NgxCallGate* gate_{};
    public:
        explicit Scope(NgxCallGate& gate) noexcept {
            if(!gate.busy_){gate.busy_=true;gate.cancelled_=false;gate_=&gate;}
        }
        ~Scope() noexcept {if(gate_){gate_->busy_=false;gate_->cancelled_=false;}}
        Scope(const Scope&)=delete;
        Scope& operator=(const Scope&)=delete;
        explicit operator bool()const noexcept{return gate_!=nullptr;}
    };
};
}
