#pragma once
#include <d3d11.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_params.h>
#include <nvsdk_ngx_helpers.h>
namespace fc4probe {
inline NVSDK_NGX_Result createSr11(ID3D11DeviceContext* c,NVSDK_NGX_Parameter* params,NVSDK_NGX_Handle** feature,
    UINT w,UINT h,UINT ow,UINT oh,bool hdr) noexcept {
    NVSDK_NGX_DLSS_Create_Params create{};
    create.Feature.InWidth=w;create.Feature.InHeight=h;
    create.Feature.InTargetWidth=ow;create.Feature.InTargetHeight=oh;
    create.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_MaxQuality;
    create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    if(hdr)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    NVSDK_NGX_Parameter_SetUI(params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,NVSDK_NGX_DLSS_Hint_Render_Preset_M);
    return NGX_D3D11_CREATE_DLSS_EXT(c,feature,params,&create);
}
inline NVSDK_NGX_Result evalSr11(ID3D11DeviceContext* c,NVSDK_NGX_Parameter* params,NVSDK_NGX_Handle* feature,
    ID3D11Texture2D* color,ID3D11Texture2D* depth,ID3D11Texture2D* motion,ID3D11Texture2D* output,
    UINT w,UINT h,bool reset) noexcept {
    NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
    eval.Feature.pInColor=color;eval.pInDepth=depth;eval.pInMotionVectors=motion;eval.Feature.pInOutput=output;
    eval.InRenderSubrectDimensions.Width=w;eval.InRenderSubrectDimensions.Height=h;
    eval.InMVScaleX=eval.InMVScaleY=1.f;eval.InPreExposure=eval.InExposureScale=1.f;
    eval.InFrameTimeDeltaInMsec=16.6667f;eval.InReset=reset?1:0;
    return NGX_D3D11_EVALUATE_DLSS_EXT(c,feature,params,&eval);
}
}
