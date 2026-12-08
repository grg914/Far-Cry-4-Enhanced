#pragma once
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstddef>
namespace fc4native {
// Synchronous, creation-local reflection. Never share across bytecode or
// threads; borrowed bytecode must outlive this scope. Preserve each caller's
// original size limit even if a larger reflection was already obtained.
class ShaderReflectionScope {
    const void* bytes_;
    std::size_t size_;
    bool attempted_{};
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection_;
public:
    ShaderReflectionScope(const void* bytes,std::size_t size) noexcept:bytes_(bytes),size_(size){}
    ShaderReflectionScope(const ShaderReflectionScope&)=delete;
    ShaderReflectionScope& operator=(const ShaderReflectionScope&)=delete;
    ID3D11ShaderReflection* get(const void* bytes,std::size_t size,std::size_t maximum) noexcept {
        if(!bytes||bytes!=bytes_||size!=size_||size<32||size>maximum)return nullptr;
        if(!attempted_){
            attempted_=true;
            if(FAILED(D3DReflect(bytes,size,IID_PPV_ARGS(reflection_.GetAddressOf()))))reflection_.Reset();
        }
        return reflection_.Get();
    }
};
// Standalone diagnostic callers continue to obtain their own reflection.
inline ID3D11ShaderReflection* shaderReflection(const void* bytes,std::size_t size,
    std::size_t maximum,ShaderReflectionScope* shared,ShaderReflectionScope& local) noexcept {
    return (shared?shared:&local)->get(bytes,size,maximum);
}
}
