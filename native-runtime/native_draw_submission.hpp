#pragma once
#include "native_hooks.hpp"
namespace fc4native {
// Stack-scoped synchronous trampoline. Never retain it beyond the callback.
// Even an inconsistent return status cannot cause an already issued draw
// to be repeated. Multiple submit attempts cannot issue multiple draws.
template<class Draw> struct NativeDrawSubmission {
    Draw& original;
    bool issued{},repeated{},attempted{},boundaryRefused{};
    bool (*admit)(void*) noexcept{};
    void* admissionUser{};
    HRESULT result=E_UNEXPECTED;
    bool checkBoundary() noexcept {
        if(admit&&!admit(admissionUser))boundaryRefused=true;
        return !boundaryRefused;
    }
    static void submit(void* p) noexcept {
        auto& self=*static_cast<NativeDrawSubmission*>(p);
        if(self.attempted){self.repeated=true;return;}
        self.attempted=true;
        // The callback may have temporarily substituted native bindings.
        // Do not issue a draw here if its proof changed; the caller falls
        // back only after the synchronous callback has restored bindings.
        if(!self.checkBoundary())return;
        self.issued=true;self.original();
    }
    bool apply(const FC4NativeGeometryCallbacks& cb,const FC4NativeGeometryDraw& info,bool& consistent) noexcept {
        if(!checkBoundary()){consistent=true;return false;}
        const auto hr=cb.apply(cb.user,&info,submit,this);result=hr;
        checkBoundary();
        // The void submit callback reports an attempt, not permission.
        // Keep contract faults distinct from a boundary refusal.
        consistent=!repeated&&((hr==S_OK)==attempted);
        return issued;
    }
};
}
