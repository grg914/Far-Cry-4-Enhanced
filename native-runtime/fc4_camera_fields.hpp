#pragma once
namespace fc4native {
struct FullCameraField {const char* name;unsigned offset,words;};
inline constexpr FullCameraField fullCameraFields[]{
    {"_InvViewMatrix",416,16},
    {"_ViewMatrix",560,16},
    {"_ViewProjectionMatrix",640,16},
    {"_CameraDirection_FOVDeg",48,4},
    {"_CameraDistances",64,4},
    {"_CameraNearPlaneSize",80,4},
    {"_CameraPositionFractions_ZOffsetWS",96,4},
    {"_CameraPositionFractions_ZOffsetWS_Previous",112,4},
    {"_CameraPosition_DistanceScale",128,4},
    {"_CameraPosition_DistanceScale_Previous",144,4},
    {"_DepthScale",224,4},
    {"_ViewportSize",832,4},
    {"_MotionVectorOffsets",848,2},
};
inline constexpr unsigned fullCameraFieldCount=13,fullCameraWordCount=86,fullCameraMask=(1u<<fullCameraFieldCount)-1;
}
