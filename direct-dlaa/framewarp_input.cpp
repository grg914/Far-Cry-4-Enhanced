// Pass 289: observe the mouse counts the game consumes (see framewarp_input.hpp).
#include "framewarp_input.hpp"
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstring>
#include <mutex>
namespace fc4fw {
namespace {
std::atomic<long long> gX[2]{}, gY[2]{};
std::atomic<unsigned long long> gCalls[2]{};

// --- DirectInput 8 (dinput.h not needed: the few layouts used are fixed).
constexpr GUID kIidDirectInput8A{0xBF798030, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
constexpr GUID kIidDirectInput8W{0xBF798031, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
constexpr GUID kGuidSysMouse{0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
constexpr DWORD kDirectInputVersion = 0x0800, kDigddPeek = 0x00000001, kDevTypeMouse = 0x12;
struct DevCaps { DWORD dwSize, dwFlags, dwDevType, dwAxes, dwButtons, dwPOVs, dwFFSamplePeriod, dwFFMinTimeResolution, dwFirmwareRevision, dwHardwareRevision, dwFFDriverVersion; };
// IDirectInput8 / IDirectInputDevice8 (A and W share these slots):
// IDirectInput8: 3 CreateDevice. Device: 2 Release, 3 GetCapabilities, 9 GetDeviceState, 10 GetDeviceData.
using CreateDeviceFn = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*);
using ReleaseFn = ULONG(STDMETHODCALLTYPE*)(void*);
using GetCapsFn = HRESULT(STDMETHODCALLTYPE*)(void*, DevCaps*);
using GetStateFn = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
using GetDataFn = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*, DWORD*, DWORD);
using Create8Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, void*);
constexpr unsigned kMaxTargets = 2;
GetStateFn oGetState[kMaxTargets]{};
GetDataFn oGetData[kMaxTargets]{};
void* gStateTarget[kMaxTargets]{};
void* gDataTarget[kMaxTargets]{};

// Which device objects are mice (GetCapabilities, once per object).
struct Known { void* dev; bool mouse; };
Known gKnown[16]{}; unsigned gKnownNext{}; std::mutex gKnownLock;
bool isMouse(void* dev) noexcept {
    {
        std::lock_guard<std::mutex> lock(gKnownLock);
        for (auto& k : gKnown) if (k.dev == dev) return k.mouse;
    }
    DevCaps caps{}; caps.dwSize = sizeof(caps);
    auto vt = *reinterpret_cast<void***>(dev);
    const bool mouse = SUCCEEDED(reinterpret_cast<GetCapsFn>(vt[3])(dev, &caps)) && (caps.dwDevType & 0xFF) == kDevTypeMouse;
    std::lock_guard<std::mutex> lock(gKnownLock);
    gKnown[gKnownNext++ % 16] = {dev, mouse};
    return mouse;
}
template <unsigned I> HRESULT STDMETHODCALLTYPE hkGetState(void* dev, DWORD bytes, void* data) {
    const HRESULT hr = oGetState[I](dev, bytes, data);
    // DIMOUSESTATE (16 bytes) / DIMOUSESTATE2 (20): LONG lX, lY first.
    if (SUCCEEDED(hr) && data && (bytes == 16 || bytes == 20)) {
        const LONG* m = static_cast<const LONG*>(data);
        gX[0].fetch_add(m[0], std::memory_order_relaxed); gY[0].fetch_add(m[1], std::memory_order_relaxed);
        gCalls[0].fetch_add(1, std::memory_order_relaxed);
    }
    return hr;
}
template <unsigned I> HRESULT STDMETHODCALLTYPE hkGetData(void* dev, DWORD objectBytes, void* data, DWORD* inOut, DWORD flags) {
    const HRESULT hr = oGetData[I](dev, objectBytes, data, inOut, flags);
    // DIDEVICEOBJECTDATA: DWORD dwOfs, dwData, ...; DIMOFS_X = 0, DIMOFS_Y = 4.
    if (SUCCEEDED(hr) && data && inOut && *inOut && !(flags & kDigddPeek) && objectBytes >= 8 && objectBytes <= 64 && isMouse(dev)) {
        long long x = 0, y = 0;
        const auto* p = static_cast<const unsigned char*>(data);
        for (DWORD i = 0; i < *inOut; ++i, p += objectBytes) {
            DWORD ofs, value; std::memcpy(&ofs, p, 4); std::memcpy(&value, p + 4, 4);
            if (ofs == 0) x += LONG(value); else if (ofs == 4) y += LONG(value);
        }
        gX[0].fetch_add(x, std::memory_order_relaxed); gY[0].fetch_add(y, std::memory_order_relaxed);
        gCalls[0].fetch_add(1, std::memory_order_relaxed);
    }
    return hr;
}
using StateHook = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
using DataHook = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*, DWORD*, DWORD);
constexpr StateHook kStateHooks[kMaxTargets]{&hkGetState<0>, &hkGetState<1>};
constexpr DataHook kDataHooks[kMaxTargets]{&hkGetData<0>, &hkGetData<1>};

bool hookDirectInput() noexcept {
    HMODULE dll = LoadLibraryW(L"dinput8.dll");
    if (!dll) return false;
    auto create = reinterpret_cast<Create8Fn>(GetProcAddress(dll, "DirectInput8Create"));
    if (!create) return false;
    unsigned states = 0, datas = 0;
    for (const GUID* iid : {&kIidDirectInput8W, &kIidDirectInput8A}) {
        void* di = nullptr;
        if (FAILED(create(GetModuleHandleW(nullptr), kDirectInputVersion, *iid, &di, nullptr)) || !di) continue;
        auto dvt = *reinterpret_cast<void***>(di);
        void* dev = nullptr;
        if (SUCCEEDED(reinterpret_cast<CreateDeviceFn>(dvt[3])(di, kGuidSysMouse, &dev, nullptr)) && dev) {
            auto vt = *reinterpret_cast<void***>(dev);
            bool seen = false;
            for (unsigned i = 0; i < states; ++i) seen |= gStateTarget[i] == vt[9];
            if (!seen && states < kMaxTargets && MH_CreateHook(vt[9], reinterpret_cast<void*>(kStateHooks[states]), reinterpret_cast<void**>(&oGetState[states])) == MH_OK &&
                MH_EnableHook(vt[9]) == MH_OK) gStateTarget[states++] = vt[9];
            seen = false;
            for (unsigned i = 0; i < datas; ++i) seen |= gDataTarget[i] == vt[10];
            if (!seen && datas < kMaxTargets && MH_CreateHook(vt[10], reinterpret_cast<void*>(kDataHooks[datas]), reinterpret_cast<void**>(&oGetData[datas])) == MH_OK &&
                MH_EnableHook(vt[10]) == MH_OK) gDataTarget[datas++] = vt[10];
            reinterpret_cast<ReleaseFn>(vt[2])(dev);
        }
        reinterpret_cast<ReleaseFn>(dvt[2])(di);
    }
    return states && datas; // dinput8 stays loaded (hooked code)
}

// --- Raw Input (WM_INPUT read by the game).
using GetRawInputDataFn = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using GetRawInputBufferFn = UINT(WINAPI*)(PRAWINPUT, PUINT, UINT);
GetRawInputDataFn oGetRawInputData{};
GetRawInputBufferFn oGetRawInputBuffer{};
void noteRaw(const RAWINPUT* r) noexcept {
    if (r->header.dwType != RIM_TYPEMOUSE || (r->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    gX[1].fetch_add(r->data.mouse.lLastX, std::memory_order_relaxed);
    gY[1].fetch_add(r->data.mouse.lLastY, std::memory_order_relaxed);
}
UINT WINAPI hkGetRawInputData(HRAWINPUT h, UINT command, LPVOID data, PUINT size, UINT header) {
    const UINT n = oGetRawInputData(h, command, data, size, header);
    if (command == RID_INPUT && data && n != UINT(-1) && n >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) && header == sizeof(RAWINPUTHEADER)) {
        noteRaw(static_cast<const RAWINPUT*>(data));
        gCalls[1].fetch_add(1, std::memory_order_relaxed);
    }
    return n;
}
UINT WINAPI hkGetRawInputBuffer(PRAWINPUT data, PUINT size, UINT header) {
    const UINT n = oGetRawInputBuffer(data, size, header);
    if (data && n != UINT(-1) && n > 0 && header == sizeof(RAWINPUTHEADER)) {
        const RAWINPUT* r = data;
        for (UINT i = 0; i < n; ++i) {
            noteRaw(r);
            r = reinterpret_cast<const RAWINPUT*>(reinterpret_cast<const unsigned char*>(r) + ((r->header.dwSize + sizeof(void*) - 1) & ~(sizeof(void*) - 1)));
        }
        gCalls[1].fetch_add(1, std::memory_order_relaxed);
    }
    return n;
}
bool hookRawInput() noexcept {
    bool ok = MH_CreateHookApi(L"user32", "GetRawInputData", reinterpret_cast<void*>(&hkGetRawInputData), reinterpret_cast<void**>(&oGetRawInputData)) == MH_OK;
    ok = ok && MH_CreateHookApi(L"user32", "GetRawInputBuffer", reinterpret_cast<void*>(&hkGetRawInputBuffer), reinterpret_cast<void**>(&oGetRawInputBuffer)) == MH_OK;
    HMODULE user = GetModuleHandleW(L"user32");
    if (!ok || !user) return false;
    return MH_EnableHook(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputData"))) == MH_OK &&
           MH_EnableHook(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputBuffer"))) == MH_OK;
}
}
const char* installInputObservers() noexcept {
    static const char* result = nullptr;
    if (result) return result;
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) return result = "minhook";
    const bool di = hookDirectInput(), raw = hookRawInput();
    return result = di && raw ? "ok" : di ? "raw_input_unhooked" : raw ? "directinput_unhooked" : "none";
}
InputTotals inputTotals() noexcept {
    InputTotals t{};
    for (int s = 0; s < 2; ++s) { t.x[s] = gX[s].load(std::memory_order_relaxed); t.y[s] = gY[s].load(std::memory_order_relaxed); }
    return t;
}
void inputCalls(unsigned long long& directInput, unsigned long long& rawInput) noexcept {
    directInput = gCalls[0].load(std::memory_order_relaxed); rawInput = gCalls[1].load(std::memory_order_relaxed);
}
}
