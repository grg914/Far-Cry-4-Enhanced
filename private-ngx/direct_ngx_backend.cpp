// Private NGX D3D11 DLAA backend for the direct route. Local authorized SDK
// build only (FC4_DIRECT_DLAA in private-ngx/CMakeLists.txt); never in hosted CI.
// Requests preset K by default (L in Ultra Performance, Pass 239); the effective model must be confirmed independently
// (NGX on-screen indicator), it is not implied by the request.
#include "../direct-dlaa/direct_dlaa_backend.hpp"
#include "../src/streamline_loader.hpp"
#include "../src/dunia_latewarp.hpp"
#include "latewarp_d3d11_feature.hpp"
#include "latewarp_submission.hpp"
#include <nvsdk_ngx_helpers.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <new>
#include <string>

namespace fc4direct {
namespace {
using Microsoft::WRL::ComPtr;
bool ok(NVSDK_NGX_Result r) noexcept { return r == NVSDK_NGX_Result_Success; }

bool readEnv(const wchar_t* name, std::wstring& out, size_t min, size_t max) noexcept {
    wchar_t buf[1024]{};
    const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
    if (n < min || n > max || n >= 1024) return false;
    out.assign(buf, n);
    return true;
}
// The loaded nvngx_dlss.dll must be the pinned file of the configured runtime
// directory, not another copy (driver update, other folder). Same contract as
// exactModule() in ngx_frame_session.cpp.
bool loadedFromPinnedPath(const std::wstring& expectedPath,const wchar_t* name=L"nvngx_dlss.dll") noexcept {
    const HMODULE h = GetModuleHandleW(name);
    if (!h) return false;
    constexpr DWORD capacity = 32768;
    std::unique_ptr<wchar_t[]> actual(new (std::nothrow) wchar_t[capacity]), expected(new (std::nothrow) wchar_t[capacity]);
    if (!actual || !expected) return false;
    const DWORD n = GetModuleFileNameW(h, actual.get(), capacity);
    const DWORD m = GetFullPathNameW(expectedPath.c_str(), capacity, expected.get(), nullptr);
    return n && n < capacity && m && m < capacity && _wcsicmp(actual.get(), expected.get()) == 0;
}
bool ordinaryDirectory(const std::wstring& p) noexcept {
    if (p.size() < 3 || p[1] != L':' || p[2] != L'\\') return false;
    const auto a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}

class NgxBackend final : public Backend {
public:
    explicit NgxBackend(bool ldrScene) noexcept : ldrScene_(ldrScene) {}
    HRESULT prepare(ID3D11DeviceContext* c, UINT w, UINT h, UINT ow, UINT oh) noexcept override {
        if (broken_ || !c || w < 64 || h < 36 || ow < w || oh < h) return E_INVALIDARG;
        const bool quality = ow != w || oh != h; // any upscaling mode
        // Mode from the runtime's render scale: 2/3 Quality, 0.58 Balanced, 1/2 Performance, 1/3 Ultra Performance.
        const double ratio = double(ow) / double(w);
        const auto perf = !quality ? NVSDK_NGX_PerfQuality_Value_DLAA : ratio < 1.62 ? NVSDK_NGX_PerfQuality_Value_MaxQuality :
            ratio < 1.86 ? NVSDK_NGX_PerfQuality_Value_Balanced : ratio < 2.5 ? NVSDK_NGX_PerfQuality_Value_MaxPerf : NVSDK_NGX_PerfQuality_Value_UltraPerformance;
        const char* modeName = !quality ? "dlaa" : perf == NVSDK_NGX_PerfQuality_Value_MaxQuality ? "quality" : perf == NVSDK_NGX_PerfQuality_Value_Balanced ? "balanced" : perf == NVSDK_NGX_PerfQuality_Value_MaxPerf ? "performance" : "ultra_performance";
        const char* presetHint = !quality ? NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA : perf == NVSDK_NGX_PerfQuality_Value_MaxQuality ? NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality :
            perf == NVSDK_NGX_PerfQuality_Value_Balanced ? NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced :
            perf == NVSDK_NGX_PerfQuality_Value_MaxPerf ? NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance : NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance;
        if(session_==fc4warp::SessionState::warpOnly)return E_ACCESSDENIED;
        HRESULT hr = init(c,false);
        if (FAILED(hr)) { broken_ = true; return hr; }
        // Pass 289: a new SR feature (mode / preset change) first drops the
        // live Frame Warp feature; it is created again at the next warp.
        dropWarp(c);
        releaseFeature();
        UINT rw = 0, rh = 0, maxw = 0, maxh = 0, minw = 0, minh = 0; float sharp = 0;
        // DLAA: render size == output size. Quality: the render size chosen by
        // the runtime (2/3) must lie in NGX's dynamic range for this output.
        if (!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(caps_, ow, oh, perf, &rw, &rh, &maxw, &maxh, &minw, &minh, &sharp))) return E_FAIL;
        if (!quality ? (rw != w || rh != h) : (w < minw || h < minh || w > maxw || h > maxh)) {
            char line[160]; std::snprintf(line, sizeof(line), "ngx_render_size_refused %ux%u optimal=%ux%u min=%ux%u max=%ux%u\r\n", w, h, rw, rh, minw, minh, maxw, maxh); note(line);
            return E_FAIL;
        }
        // Preset K by default since Pass 239 (owner's choice after the f3a1ce0
        // trial: K 3.2 ms vs M 6.3 ms in Quality); before: M; K is lighter (DLSS guide 3.12: M is peak
        // performant on RTX 40 and above); L, NVIDIA's Ultra Performance model, by
        // default in Ultra Performance.
        wchar_t presetName[4]{};
        const bool presetSet = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_PRESET", presetName, 4) == 1;
        const wchar_t pc = presetSet ? wchar_t(presetName[0] & ~0x20) : perf == NVSDK_NGX_PerfQuality_Value_UltraPerformance ? L'L' : L'K'; // Pass 239: K by default (owner's choice: DLSS 3.2 vs 6.3 ms for M in Quality)
        const char presetChar = pc == L'K' ? 'K' : pc == L'L' ? 'L' : 'M';
        NVSDK_NGX_Parameter_SetUI(params_, presetHint, presetChar == 'K' ? NVSDK_NGX_DLSS_Hint_Render_Preset_K :
            presetChar == 'L' ? NVSDK_NGX_DLSS_Hint_Render_Preset_L : NVSDK_NGX_DLSS_Hint_Render_Preset_M);
        NVSDK_NGX_DLSS_Create_Params create{};
        create.Feature.InWidth = w; create.Feature.InHeight = h;
        create.Feature.InTargetWidth = ow; create.Feature.InTargetHeight = oh;
        create.Feature.InPerfQualityValue = perf;
        // Enhanced/DLAA consumes the linear HDR scene; Moteur consumes the
        // game's already tone-mapped LDR picture. Match that real contract.
        create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
        // Pass 283: the game's exposure by default. The compose pass applies
        // its tone curve to the HDR scene as it is (no exposure texture or
        // factor), so the exposure that matches the game is 1.0: a 1x1 texture,
        // no AutoExposure. FC4_DIRECT_DLSS_EXPOSURE=auto (menu row) keeps the
        // old estimate by DLSS.
        gameExposure_ = false;
        if (!ldrScene_) {
            create.InFeatureCreateFlags |= NVSDK_NGX_DLSS_Feature_Flags_IsHDR;
            wchar_t mode[8]{};
            const bool autoRequested = GetEnvironmentVariableW(L"FC4_DIRECT_DLSS_EXPOSURE", mode, 8) == 4 && !_wcsicmp(mode, L"auto");
            if (!autoRequested && !exposure_) {
                ComPtr<ID3D11Device> device; c->GetDevice(device.GetAddressOf());
                const float one = 1.f;
                D3D11_TEXTURE2D_DESC td{}; td.Width = td.Height = td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
                td.Format = DXGI_FORMAT_R32_FLOAT; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA init{&one, sizeof(one), sizeof(one)};
                if (device) device->CreateTexture2D(&td, &init, exposure_.GetAddressOf());
            }
            gameExposure_ = !autoRequested && exposure_;
            if (!gameExposure_) create.InFeatureCreateFlags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            note(gameExposure_ ? "ngx_exposure=game value=1.0\r\n" : autoRequested ? "ngx_exposure=auto requested\r\n" : "ngx_exposure=auto no_texture\r\n");
        }
        note(ldrScene_ ? "ngx_scene_encoding=ldr\r\n" : "ngx_scene_encoding=hdr\r\n");
        const auto made = NGX_D3D11_CREATE_DLSS_EXT(c, &feature_, params_, &create);
        unsigned preset = 0;
        const bool readback = ok(NVSDK_NGX_Parameter_GetUI(params_, presetHint, &preset));
        char line[224];
        std::snprintf(line, sizeof(line), "ngx_create %ux%u -> %ux%u mode=%s result=0x%08x preset_requested=%c preset_readback=%u range=%ux%u..%ux%u\r\n",
            w, h, ow, oh, modeName, unsigned(made), presetChar, readback ? preset : 0u, minw, minh, maxw, maxh);
        note(line);
        if (!ok(made) || !feature_) { feature_ = nullptr; return E_FAIL; }
        if (!loadedFromPinnedPath(directory_ + L"nvngx_dlss.dll")) {
            note("ngx_runtime_not_pinned_path\r\n");
            releaseFeature(); broken_ = true; return E_FAIL;
        }
        return S_OK;
    }
    HRESULT evaluate(ID3D11DeviceContext* c, const BackendInputs& in) noexcept override {
        if (broken_ || session_!=fc4warp::SessionState::sr || !sessionOwner(c) || !feature_ || !in.color || !in.depth || !in.motion || !in.output) return E_INVALIDARG;
        NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
        eval.Feature.pInColor = in.color; eval.Feature.pInOutput = in.output;
        eval.pInDepth = in.depth; eval.pInMotionVectors = in.motion;
        eval.InRenderSubrectDimensions.Width = in.width; eval.InRenderSubrectDimensions.Height = in.height;
        eval.InJitterOffsetX = in.jitterX; eval.InJitterOffsetY = in.jitterY;
        eval.InMVScaleX = in.mvScaleX; eval.InMVScaleY = in.mvScaleY;
        eval.InReset = in.reset ? 1 : 0;
        eval.InPreExposure = 1.f; eval.InExposureScale = 1.f;
        if (gameExposure_) eval.pInExposureTexture = exposure_.Get();
        eval.InFrameTimeDeltaInMsec = in.frameTimeMs;
        const auto r = NGX_D3D11_EVALUATE_DLSS_EXT(c, feature_, params_, &eval);
        if (!ok(r)) {
            char line[96]; std::snprintf(line, sizeof(line), "ngx_evaluate_failed result=0x%08x\r\n", unsigned(r)); note(line);
            return E_FAIL;
        }
        return S_OK;
    }
    bool inspectLatewarpCamera(const WarpCameraObservation& observation) noexcept override {
        QualifiedWarpMatrices pair{};
        // Use the existing camera decoder through fc4_adapter. No SL runtime
        // calls, no NGX parameter writes and no new session.
        return fc4::packDuniaLatewarp(observation.rendered,observation.target,observation.width,observation.height,pair);
    }
    bool prepareLatewarp(ID3D11DeviceContext* c,UINT w,UINT h,const WarpLiveBoundary& boundary) noexcept override {
        if(!boundary.verified()||boundary.fp16Qualification||boundary.poisonQualification||broken_||!fc4warp::validExtent(w,h)||!healthy(c))return false;
        if(session_==fc4warp::SessionState::fresh){
            // Do not initialize a missing SR session implicitly. Only a
            // qualified native-render caller may request a warp-only startup.
            if(!boundary.nativeWithoutSr)return false;
            if(FAILED(init(c,true))){broken_=true;return false;}
        }
        if(fc4warp::sessionAction(session_,boundary.nativeWithoutSr,sessionOwner(c))!=fc4warp::SessionAction::reuse||
           !latewarp_.updateOther(c,params_,feature_,caps_))return false;
        // Caller proof covers its HUD/publication work; the backend also
        // requires its own completed event for prior SDK operations.
        if(!boundary.live&&!warpSubmission_.ready(c))return false;
        const auto action=latewarp_.plan(c,w,h,boundary.previousWorkRetired);
        if(action==fc4warp::ExtentAction::refuse||!ensureWarpModules(c))return false;
        if(action==fc4warp::ExtentAction::reuse)return warpModulesExact();
        if(action==fc4warp::ExtentAction::retireThenCreate){
            if(boundary.live){dropWarp(c);return false;} // created again next frame
            (void)retireLatewarp(c,true);return false; // recreate only after release event
        }
        if(!(boundary.live?warpSubmission_.beginLive(c):warpSubmission_.begin(c)))return false;
        NVSDK_NGX_Result result{};
        if(!latewarp_.allocate(c,warpModulesExact(),result)||!warpModulesExact()||!healthy(c)||
           !latewarp_.create(c,w,h,true,result)||!warpModulesExact()||!healthy(c)){
            char line[112];std::snprintf(line,sizeof(line),"ngx_latewarp_create_failed %ux%u result=0x%08x\r\n",w,h,unsigned(result));note(line);
            quarantineWarp();return false;
        }
        {char line[96];std::snprintf(line,sizeof(line),"ngx_latewarp_created %ux%u\r\n",w,h);note(line);}
        if(!warpSubmission_.end(c)){quarantineWarp();return false;}
        return true; // creation submitted; evaluation waits for its event without blocking

    }
    bool evaluateLatewarp(ID3D11DeviceContext* c,const fc4warp::D3D11Feature::Input& in,
                          const WarpLiveBoundary& boundary) noexcept override {
        if(!boundary.verified()||boundary.fp16Qualification||boundary.poisonQualification||boundary.frame!=in.frame||broken_||
           fc4warp::sessionAction(session_,boundary.nativeWithoutSr,sessionOwner(c))!=fc4warp::SessionAction::reuse||
           in.depthConvention!=fc4warp::DepthConvention::reverseZ||
           !latewarp_.readyFor(c,in.width,in.height)||!latewarp_.updateOther(c,params_,feature_,caps_))return false;
        // Caller must supply qualified transparent UI; external HUD separate.
        // No live proof of UI or motion semantics currently exists.
        if(!warpModulesExact()||!healthy(c)){quarantineWarp();return false;}
        if(!(boundary.live?warpSubmission_.beginLive(c):warpSubmission_.begin(c)))return false;
        fc4warp::D3D11Feature::Input held{};
        if(!warpSubmission_.retain(c,in,held)){warpSubmission_.cancelUnused(c);return false;}
        NVSDK_NGX_Result result{};
        if(!latewarp_.evaluate(c,held,true,result)||!warpModulesExact()||!healthy(c)){
            char line[96];std::snprintf(line,sizeof(line),"ngx_latewarp_evaluate_failed result=0x%08x\r\n",unsigned(result));note(line);
            quarantineWarp();return false;
        }
        if(!warpSubmission_.end(c)){quarantineWarp();return false;}
        return true; // submission only; not retirement or publication
    }
    bool retireLatewarp(ID3D11DeviceContext* c,bool retired) noexcept override {
        if(!retired||!sessionOwner(c)||!latewarp_.updateOther(c,params_,feature_,caps_)||
           !warpSubmission_.ready(c))return false;
        if(!latewarp_.hasMap()&&!latewarp_.hasFeature())return true;
        if(!warpModulesExact()||!healthy(c)){quarantineWarp();return false;}
        if(!warpSubmission_.begin(c))return false;
        if(!latewarp_.releaseRetired(c,true,true)||!warpModulesExact()||!healthy(c)){
            quarantineWarp();return false;
        }
        if(!warpSubmission_.end(c)){quarantineWarp();return false;}
        return false; // release submitted; next nonblocking poll confirms retirement
    }
    void release(ID3D11DeviceContext* c) noexcept override {
        dropWarp(c); // Pass 289
        releaseFeature();
    }

private:
    // Pass 289: release the live warp feature and its map now. D3D11 keeps
    // the GPU resources alive until queued work completes; the SDK handles
    // are not used again. A failure only disables Frame Warp.
    void dropWarp(ID3D11DeviceContext* c) noexcept {
        if(!latewarp_.hasMap()&&!latewarp_.hasFeature())return;
        if(!sessionOwner(c)||!latewarp_.releaseRetired(c,warpModulesExact(),true)){
            quarantineWarp();note("ngx_latewarp_drop_failed frame_warp_off\r\n");return;
        }
        note("ngx_latewarp_dropped\r\n");
    }
    void quarantineWarp() noexcept {latewarp_.quarantine();warpSubmission_.quarantine();}
    static bool healthy(ID3D11DeviceContext* c) noexcept {
        if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
        return device&&device->GetDeviceRemovedReason()==S_OK;
    }
    bool sessionOwner(ID3D11DeviceContext* c)const noexcept {
        return c&&sessionContext_.Get()==c&&sessionThread_==GetCurrentThreadId();
    }
    bool warpModulesCompatible()const noexcept {
        return warpPinned_&&!GetModuleHandleW(L"nvngx_dlssnr.dll")&&!GetModuleHandleW(L"sl.interposer.dll")&&
            (!GetModuleHandleW(L"nvngx_dlss.dll")||loadedFromPinnedPath(directory_+L"nvngx_dlss.dll"))&&
            (!GetModuleHandleW(L"nvngx_latewarp.dll")||loadedFromPinnedPath(warpPath_,L"nvngx_latewarp.dll"));
    }
    bool warpModulesExact()const noexcept {
        return warpModulesCompatible()&&GetModuleHandleW(L"nvngx_dlss.dll")&&GetModuleHandleW(L"nvngx_latewarp.dll");
    }
    bool pinWarp() noexcept {
        // Exact T51/T52 pair, already reviewed and signed in isolated trials.
        constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
        constexpr char warpHash[]="4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2";
        if(std::strcmp(FC4_NGX_PINNED_DLL_SHA256,srHash)!=0||
           GetModuleHandleW(L"nvngx_dlssnr.dll")||GetModuleHandleW(L"sl.interposer.dll"))return false;
        if(!warpPinned_){
            warpPath_=directory_+L"nvngx_latewarp.dll";
            if(warpPin_.open(warpPath_.c_str(),warpHash)!=S_OK)return false;
            warpPinned_=true;
        }
        return warpModulesCompatible();
    }
    bool queryFeature(IDXGIAdapter* adapter,NVSDK_NGX_Feature feature) noexcept {
        if(!adapter||!warpModulesCompatible())return false;
        NVSDK_NGX_FeatureDiscoveryInfo info{};
        info.SDKVersion=NVSDK_NGX_Version_API;
        info.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
        info.Identifier.v.ProjectDesc.ProjectId=guid_;
        info.Identifier.v.ProjectDesc.EngineType=NVSDK_NGX_ENGINE_TYPE_CUSTOM;
        info.Identifier.v.ProjectDesc.EngineVersion="FC4Enhanced-Direct";
        info.ApplicationDataPath=data_.c_str();info.FeatureInfo=&common_;
        info.FeatureID=feature;
        NVSDK_NGX_FeatureRequirement requirement{};
        requirement.FeatureSupported=NVSDK_NGX_FeatureSupportResult_NotImplemented;
        const auto result=NVSDK_NGX_D3D11_GetFeatureRequirements(adapter,&info,&requirement);
        return ok(result)&&requirement.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported&&warpModulesCompatible();
    }
    bool ensureWarpModules(ID3D11DeviceContext* c) noexcept {
        if(warpAttempted_){
            if(warpDiscovered_&&!warpModulesExact())latewarp_.quarantine();
            return warpDiscovered_&&warpModulesExact();
        }
        warpAttempted_=true;
        if(!loadedFromPinnedPath(directory_+L"nvngx_dlss.dll")){note("ngx_latewarp_refused sr_not_pinned_path\r\n");return false;}
        if(!pinWarp()){
            // Pass 289: say why (the exact reviewed SR / Latewarp pair is required).
            note(std::strcmp(FC4_NGX_PINNED_DLL_SHA256,"d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e")!=0?
                "ngx_latewarp_refused sr_not_reviewed_pair\r\n":!warpPinned_?"ngx_latewarp_refused latewarp_dll_missing_or_other_hash\r\n":
                "ngx_latewarp_refused module_conflict\r\n");
            return false;
        }
        ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
        ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;
        if(!device||FAILED(device.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf())))return false;
        warpDiscovered_=queryFeature(adapter.Get(),NVSDK_NGX_Feature_Reserved15)&&warpModulesExact()&&healthy(c);
        if(!warpDiscovered_)latewarp_.quarantine();
        note(warpDiscovered_?"ngx_latewarp_same_session_discovery_ok\r\n":"ngx_latewarp_same_session_discovery_refused\r\n");
        return warpDiscovered_;
    }
    HRESULT init(ID3D11DeviceContext* c,bool nativeWithoutSr) noexcept {
        const auto action=fc4warp::sessionAction(session_,nativeWithoutSr,sessionOwner(c));
        if(action==fc4warp::SessionAction::reuse)return S_OK;
        if(action!=fc4warp::SessionAction::start||!healthy(c))return E_INVALIDARG;
        // One-shot startup. All partial failures remain terminal, including
        // a successful SDK Init followed by capability or ownership failure.
        session_=fc4warp::SessionState::terminal;
        std::wstring runtime, data, guidW;
        if (!readEnv(L"FC4_ENHANCED_NGX_RUNTIME", runtime, 3, 1023) || !readEnv(L"FC4_ENHANCED_NGX_DATA", data, 3, 1023) ||
            !readEnv(L"FC4_ENHANCED_NGX_PROJECT_GUID", guidW, 36, 36) || !ordinaryDirectory(runtime) || !ordinaryDirectory(data))
            return E_INVALIDARG;
        for (size_t i = 0; i < 36; ++i) {
            const wchar_t ch = guidW[i];
            const bool hyphen = i == 8 || i == 13 || i == 18 || i == 23;
            if (hyphen ? ch != L'-' : !((ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F'))) return E_INVALIDARG;
            guid_[i] = char(ch);
        }
        // Pass 294: Streamline (frame generation, D3D12 presenter) may be
        // loaded; it shares NGX with us under the same project id.
        if (GetModuleHandleW(L"nvngx_dlss.dll") ||
            (nativeWithoutSr&&(GetModuleHandleW(L"nvngx_latewarp.dll")||GetModuleHandleW(L"nvngx_dlssnr.dll")))) return E_INVALIDARG;
        directory_ = runtime; if (directory_.back() != L'\\') directory_ += L'\\';
        data_ = data;
        // Keep the exact pinned runtime open (no replacement while loaded).
        const std::wstring dll = directory_ + L"nvngx_dlss.dll";
        if (pinned_.open(dll.c_str(), FC4_NGX_PINNED_DLL_SHA256) != S_OK) return E_ACCESSDENIED;
        ComPtr<ID3D11Device> device; c->GetDevice(device.GetAddressOf());
        ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter; DXGI_ADAPTER_DESC desc{};
        if (!device || FAILED(device.As(&dx)) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) ||
            FAILED(adapter->GetDesc(&desc)) || desc.VendorId != 0x10de) return E_INVALIDARG;
        paths_[0] = directory_.c_str();
        common_.PathListInfo.Path = paths_; common_.PathListInfo.Length = 1;
        // NGX's own log files go to the trial's data directory (ngx-data).
        common_.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_ON;
        if(nativeWithoutSr){
            // Reuse the isolated T52 pre/post discovery sequence, without
            // SR feature creation. Keep the exact pair pinned for process life.
            warpAttempted_=true;
            if(!pinWarp()||!queryFeature(adapter.Get(),NVSDK_NGX_Feature_SuperSampling)||
               !queryFeature(adapter.Get(),NVSDK_NGX_Feature_Reserved15)||!warpModulesExact())return E_FAIL;
        }
        if (!ok(NVSDK_NGX_D3D11_Init_with_ProjectID(guid_, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "FC4Enhanced-Direct",
            data_.c_str(), device.Get(), &common_))) { note("ngx_init_failed\r\n"); return E_FAIL; }
        if(nativeWithoutSr&&(!warpModulesCompatible()||
           !queryFeature(adapter.Get(),NVSDK_NGX_Feature_SuperSampling)||
           !queryFeature(adapter.Get(),NVSDK_NGX_Feature_Reserved15)||!warpModulesExact()))return E_FAIL;
        int available = 0;
        if (!ok(NVSDK_NGX_D3D11_GetCapabilityParameters(&caps_)) || !caps_ ||
            !ok(NVSDK_NGX_Parameter_GetI(caps_, NVSDK_NGX_Parameter_SuperSampling_Available, &available)) || available != 1) {
            note("ngx_capability_failed\r\n"); return E_FAIL;
        }
        if(nativeWithoutSr){
            int driver=1;
            if(!ok(NVSDK_NGX_Parameter_GetI(caps_,NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver,&driver))||
               driver!=0||!warpModulesExact()||!healthy(c))return E_FAIL;
            // The SR capability query is a T52 control, not an SR feature.
            // params_ and feature_ remain null for the whole native session.
            warpDiscovered_=true;
        }else if(!ok(NVSDK_NGX_D3D11_AllocateParameters(&params_))||!params_||params_==caps_){
            note("ngx_capability_failed\r\n");return E_FAIL;
        }
        if(!latewarp_.bindInitialized(c,params_))return E_FAIL;
        sessionContext_=c;sessionThread_=GetCurrentThreadId();
        session_=nativeWithoutSr?fc4warp::SessionState::warpOnly:fc4warp::SessionState::sr;
        note(nativeWithoutSr?"ngx_init_warp_only_no_sr_feature\r\n":"ngx_init_ok\r\n");
        return S_OK;
    }
    void releaseFeature() noexcept {
        if (feature_) { NVSDK_NGX_D3D11_ReleaseFeature(feature_); feature_ = nullptr; }
    }
    void note(const char* line) noexcept {
        wchar_t path[260]{};
        const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", path, 260);
        if (!n || n >= 260) return;
        // FILE_SHARE_WRITE: the runtime keeps the same log open for appending.
        HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;
        DWORD w = 0; WriteFile(f, line, DWORD(std::strlen(line)), &w, nullptr); CloseHandle(f);
    }
    fc4warp::D3D11Feature latewarp_;
    fc4warp::Submission warpSubmission_;
    fc4::VerifiedFile pinned_,warpPin_;
    std::wstring directory_, data_,warpPath_;
    bool warpAttempted_{},warpPinned_{},warpDiscovered_{};
    char guid_[37]{};
    const wchar_t* paths_[1]{};
    NVSDK_NGX_FeatureCommonInfo common_{};
    NVSDK_NGX_Parameter* caps_{}, *params_{};
    NVSDK_NGX_Handle* feature_{};
    const bool ldrScene_;
    ComPtr<ID3D11Texture2D> exposure_; // Pass 283: 1x1 R32_FLOAT, 1.0
    bool gameExposure_{};
    ComPtr<ID3D11DeviceContext> sessionContext_;
    DWORD sessionThread_{};
    fc4warp::SessionState session_{fc4warp::SessionState::fresh};
    bool broken_{};
};
} // namespace

// The SDK is intentionally never shut down: the process owns it until exit,
// matching the existing private host's quarantine policy.
Backend* createBackend(bool ldrScene) noexcept { return new (std::nothrow) NgxBackend(ldrScene); }

} // namespace fc4direct
