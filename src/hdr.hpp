#pragma once
namespace fc4::hdr {
// Controlled host calibration. exposureEv is a relative adjustment to the
// supplied scene, not a measured engine exposure; zero preserves old behavior.
// blackClipNits is an optional scene-only near-black cutoff, not the panel's
// physical minimum luminance. Zero preserves all original shadow detail.
struct Settings {float peak{1000},paperWhite{203},uiWhite{180};
                 float exposureEv{0},blackClipNits{0};};
struct Rgb {float r,g,b;};
bool valid(Settings) noexcept;
// Input linear Rec.709 scene color, 1 = reference diffuse white. Output linear scRGB (1 = 80 nits).
// A real engine host must confirm pre-tonemap input, scale and UI separation.
Rgb sceneToScRgb(Rgb scene,Settings) noexcept;
Rgb compositeUi(Rgb sceneScRgb,Rgb uiLinear,float alpha,Settings) noexcept;
struct Evidence {bool preTonemap{},linearRec709{},referenceWhiteCalibrated{},uiSeparate{},swapchainReady{},displayHdr{},shaderBound{};};
bool canActivate(Settings,Evidence) noexcept;
}
