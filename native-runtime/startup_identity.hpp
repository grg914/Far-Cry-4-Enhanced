#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cwchar>
namespace fc4native {
// Return-address provenance, not a function entry, stack trace, or owner proof.
// Only the main executable and FC64 are disclosed; never export ASLR addresses.
struct StartupCaller {const char* module="unknown";std::uint32_t rva{},beginRva{},endRva{};};
inline StartupCaller startupCaller(const void* address) noexcept {
    if(!address)return {};
    MEMORY_BASIC_INFORMATION memory{};
    if(VirtualQuery(address,&memory,sizeof(memory))!=sizeof(memory)||memory.Type!=MEM_IMAGE||
       memory.State!=MEM_COMMIT||(memory.Protect&PAGE_GUARD))return {};
    const auto protection=memory.Protect&0xff;
    if(protection!=PAGE_EXECUTE&&protection!=PAGE_EXECUTE_READ&&
       protection!=PAGE_EXECUTE_READWRITE&&protection!=PAGE_EXECUTE_WRITECOPY)return {};
    const auto base=reinterpret_cast<std::uintptr_t>(memory.AllocationBase);
    const auto pc=reinterpret_cast<std::uintptr_t>(address);
    if(!base||pc<=base||pc-base>0xffffffffull)return {};
    const auto module=static_cast<HMODULE>(memory.AllocationBase);
    const char* name=nullptr;
    if(module==GetModuleHandleW(nullptr))name="process_exe";
    else if(module==GetModuleHandleW(L"FC64.dll"))name="fc64";
    if(!name)return {};
    StartupCaller result{name,static_cast<std::uint32_t>(pc-base)};
#if defined(_M_X64)
    // Return PC minus one, within the checked executable region.
    // No stack walk, code extraction, guessed call or retained pointer.
    if(pc>reinterpret_cast<std::uintptr_t>(memory.BaseAddress)){
        DWORD64 imageBase=0;
        const auto* entry=RtlLookupFunctionEntry(static_cast<DWORD64>(pc-1),&imageBase,nullptr);
        RUNTIME_FUNCTION copy{};SIZE_T read=0;
        if(entry&&imageBase==base&&
           ReadProcessMemory(GetCurrentProcess(),entry,&copy,sizeof(copy),&read)&&read==sizeof(copy)&&
           copy.BeginAddress&&copy.BeginAddress<=result.rva-1&&result.rva-1<copy.EndAddress){
            result.beginRva=copy.BeginAddress;result.endRva=copy.EndAddress;
        }
    }
#endif
    return result;
}
// Opt-in bounded observation only. IDs correlate observed COM addresses
// during this process, not ownership/lifetime: an address can be reused.
// No persistent COM references, raw addresses, titles, or HWNDs in output.
// Absence of an event (or an unobserved API) is never proof of absence.
class StartupIdentityTrace {
    SRWLOCK lock_=SRWLOCK_INIT;
    HANDLE file_=INVALID_HANDLE_VALUE;
    bool tried_{};
    unsigned count_{};
    std::array<std::uintptr_t,16> devices_{},chains_{},windows_{};
    template<class T> static unsigned id(std::array<std::uintptr_t,16>& table,T* p) noexcept {
        const auto key=reinterpret_cast<std::uintptr_t>(p);
        if(!key)return 0;
        for(unsigned i=0;i<table.size();++i)if(table[i]==key)return i+1;
        for(unsigned i=0;i<table.size();++i)if(!table[i]){table[i]=key;return i+1;}
        return 0; // unknown or exhausted
    }
public:
    static bool enabled() noexcept {
        static const bool value=[]() noexcept {
            wchar_t flag[2]{};
            return GetEnvironmentVariableW(L"FC4_ENHANCED_STARTUP_IDENTITY",flag,2)==1&&flag[0]==L'1';
        }();
        return value;
    }
    unsigned record(const char* event,ID3D11Device* d,IDXGISwapChain* chain,UINT flags=0,const void* returnAddress=nullptr) noexcept {
        if(!enabled())return 0;
        AcquireSRWLockExclusive(&lock_);
        struct Unlock {SRWLOCK* lock;~Unlock(){ReleaseSRWLockExclusive(lock);}} unlock{&lock_};
        if(count_>=64)return 0;
        if(!tried_){
            tried_=true;
            wchar_t path[1024]{};
            const auto n=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
            constexpr wchar_t suffix[]=L".startup.csv";
            if(n>=4&&n<1024&&n+std::size(suffix)<=1024&&path[1]==L':'&&path[2]==L'\\'){
                std::wmemcpy(path+n,suffix,std::size(suffix));
                file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            }
            if(file_!=INVALID_HANDLE_VALUE){
                constexpr char headings[]="seq,event,pid,tid,device_id,chain_id,window_id,width,height,format,buffers,swap_effect,windowed,flags,caller_module,return_rva,live_begin_rva,live_end_rva\n";
                DWORD written=0;
                if(!WriteFile(file_,headings,sizeof(headings)-1,&written,nullptr)||written!=sizeof(headings)-1){
                    CloseHandle(file_);file_=INVALID_HANDLE_VALUE;
                }
            }
        }
        if(file_==INVALID_HANDLE_VALUE)return 0;
        using Microsoft::WRL::ComPtr;
        ComPtr<ID3D11Device> actual;
        ComPtr<IUnknown> deviceId,chainId;
        DXGI_SWAP_CHAIN_DESC desc{};
        if(chain){
            // Only query DXGI and IUnknown, never the immediate context.
            if(SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(actual.GetAddressOf()))))d=actual.Get();
            else d=nullptr;
            chain->QueryInterface(IID_PPV_ARGS(chainId.GetAddressOf()));
            if(FAILED(chain->GetDesc(&desc)))desc={};
        }
        if(d)d->QueryInterface(IID_PPV_ARGS(deviceId.GetAddressOf()));
        const auto di=id(devices_,deviceId.Get()),ci=id(chains_,chainId.Get()),wi=id(windows_,desc.OutputWindow);
        const auto caller=startupCaller(returnAddress);
        char line[320]{};
        const int n=std::snprintf(line,sizeof(line),"%u,%s,%lu,%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%s,%u,%u,%u\n",
            ++count_,event,GetCurrentProcessId(),GetCurrentThreadId(),di,ci,wi,
            desc.BufferDesc.Width,desc.BufferDesc.Height,static_cast<unsigned>(desc.BufferDesc.Format),
            desc.BufferCount,static_cast<unsigned>(desc.SwapEffect),desc.Windowed?1u:0u,flags,caller.module,caller.rva,caller.beginRva,caller.endRva);
        if(n>0&&n<static_cast<int>(sizeof(line))){
            DWORD written=0;
            if(!WriteFile(file_,line,static_cast<DWORD>(n),&written,nullptr)||written!=static_cast<DWORD>(n)){
                CloseHandle(file_);file_=INVALID_HANDLE_VALUE;
            }else if(di&&ci)return count_;
        }
        return 0;
    }
};
// Avoid COM queries/locking on ordinary Presents. At most eight observed
// distinct interface addresses per thread; address reuse is a limitation.
struct StartupPresentSeen {
    std::array<IDXGISwapChain*,8> keys{};
    std::array<unsigned,8> phases{};
    bool first(IDXGISwapChain* chain,unsigned phase) noexcept {
        if(!chain)return false;
        for(unsigned i=0;i<keys.size();++i){
            if(!keys[i])keys[i]=chain;
            if(keys[i]==chain){
                if(phases[i]&phase)return false;
                phases[i]|=phase;return true;
            }
        }
        return false;
    }
};
}
