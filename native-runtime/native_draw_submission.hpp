#pragma once
#include "native_hooks.hpp"
namespace fc4native {
// Stack-scoped synchronous trampoline. Never retain it beyond the callback.
// Even an inconsistent return status cannot cause an already issued draw
// to be repeated. Multiple submit attempts cannot issue multiple draws.
template<class Draw> struct NativeDrawSubmission {
    Draw& original;
    bool issued{},repeated{};
    static void submit(void* p) noexcept {
        auto& self=*static_cast<NativeDrawSubmission*>(p);
        if(self.issued){self.repeated=true;return;}
        self.issued=true;self.original();
    }
    bool apply(const FC4NativeGeometryCallbacks& cb,const FC4NativeGeometryDraw& info,bool& consistent) noexcept {
        const auto hr=cb.apply(cb.user,&info,submit,this);
        consistent=!repeated&&((hr==S_OK)==issued);
        return issued;
    }
};
}
