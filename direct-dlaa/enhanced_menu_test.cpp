// Far Cry Enhanced rows: entry indexes and value clamping.
#include "enhanced_menu.hpp"
#include "enhanced_menu_text.hpp"
#include "karma_meter_policy.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>

namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++failures; } }
}

int main() {
    using namespace fc4menu::detail;
    using fc4menu::detail::Group;
    // Exercise every pair of persisted controls, including nonzero defaults.
    constexpr int maxValue[]{5,3,2,3,1,2,1,2,2,2,2,2,2,2,4,1,1,1,2,2,2,1,5,
                             5,3,1,1,1,6,2,3,3,4,1,1,1,2,2,1,1,2,1,4,6,3,1,4,4,4,5,4,4,4,1,2,1,1,2,1,1,1,1,1,3};
    static_assert(sizeof(maxValue)/sizeof(int)==kRows && kRows<=64);
    for(int a=0;a<kRows;++a) for(int b=a+1;b<kRows;++b) {
        for(int x=0;x<=maxValue[a];++x) for(int y=0;y<=maxValue[b];++y) {
            const auto pair=withValue(withValue({},a,x),b,y);
            char data[2048]{};
            const size_t n=formatSettings(pair,data,sizeof(data));
            fc4menu::Settings parsed{};
            check(n && parseSettings(data,n,parsed)==kRows && sameSettings(parsed,pair),"pair roundtrip");
            check(sameSettings(pair,withValue(withValue({},b,y),a,x)),"independent rows");
            check(sameSettings(pair,withValue(pair,a,-1)) && sameSettings(pair,withValue(pair,b,maxValue[b]+1)),"pair bounds");
            check(!sameSettings(pair,withValue(pair,a,x?0:1)) && !sameSettings(pair,withValue(pair,b,y?0:1)),"distinct rows");
        }
    }
    int row = -1;
    check(ourRow(0x7E01, &row) && row == 0, "first row");
    check(ourRow(0x7E04, &row) && row == 3, "counter row");
    check(ourRow(0x7E05, &row) && row == 4, "af16 row");
    check(ourRow(0x7E07, &row) && row == 6, "mip0 row");
    check(ourRow(0x7E08, &row) && row == 7, "detail row");
    check(ourRow(0x7E09, &row) && row == 8, "sharp row");
    check(ourRow(0x7E0A, &row) && row == 9, "lod row");
    check(ourRow(0x7E0C, &row) && row == 11, "shadows row");
    check(ourRow(0x7E0E, &row) && row == 13, "vibrance row");
    check(ourRow(0x7E0F, &row) && row == 14, "fov row");
    check(ourRow(0x7E10, &row) && row == 15, "a2c row");
    check(ourRow(0x7E11, &row) && row == 16, "dof row");
    check(ourRow(0x7E12, &row) && row == 17, "post target row");
    check(ourRow(0x7E14, &row) && row == 19, "world row");
    check(ourRow(0x7E15, &row) && row == 20, "blood row");
    check(ourRow(0x7E16, &row) && row == 21, "hd textures row");
    check(ourRow(0x7E17, &row) && row == 22, "weapon fov row");
    check(ourRow(0x7E1A, &row) && row == 25, "water row");
    check(ourRow(0x7E1B, &row) && row == 26, "dx12 row");
    check(ourRow(0x7E1D, &row) && row == 28, "hdr white row");
    check(ourRow(0x7E1E, &row) && row == 29, "dlss route row");
    check(ourRow(0x7E1F, &row) && row == 30, "contrast row");
    check(ourRow(0x7E24, &row) && row == 35, "last row (water colour)");
    check(ourRow(0x7E25, &row) && row == 36, "NR Enhanced");
    check(ourRow(0x7E26, &row) && row == 37, "NR Motor");
    check(ourRow(0x7E27, &row) && row == 38, "Latewarp Enhanced");
    check(ourRow(0x7E28, &row) && row == 39, "Latewarp Motor");
    check(ourRow(0x7E3A, &row) && row == 57, "aim dot row");
    check(ourRow(0x7E3B, &row) && row == 58 && ourRow(0x7E3C, &row) && row == 59, "Pass 283 exposure and sparks rows");
    check(ourRow(0x7E3D, &row) && row == 60, "Pass 285 mouse fix row");
    check(ourRow(0x7E3E, &row) && row == 61 && ourRow(0x7E3F, &row) && row == 62, "Pass 287 startup videos and sights rows");
    check(ourRow(0x7E40, &row) && row == 63, "Pass 293 frame generation row");
    check(!ourRow(0x7E00, &row) && !ourRow(0x7E41, &row) && !ourRow(0x48, &row), "game rows");
    fc4menu::Settings s{};
    s = withValue(s, 0, 3); check(s.mode == 3, "mode");
    s = withValue(s, 0, 6); check(s.mode == 3, "mode range");
    { const auto off = fc4menu::detail::withValue(s, 0, 5); check(off.mode == 5, "mode off"); }
    s = withValue(s, 1, 3); check(s.preset == 3, "preset");
    s = withValue(s, 2, 2); check(s.reflex == 2, "reflex");
    s = withValue(s, 2, 3); check(s.reflex == 2, "reflex range");
    s = withValue(s, 3, 2); check(s.counter == 2, "counter");
    s = withValue(s, 4, 1); check(s.af == 1 && s.mode == 3 && s.preset == 3 && s.reflex == 2 && s.counter == 2, "af16");
    s = withValue(s, 4, 2); check(s.af == 1, "af16 range");
    s = withValue(s, 5, 2); check(s.stream == 2 && s.af == 1, "stream");
    s = withValue(s, 5, 3); check(s.stream == 2, "stream range");
    s = withValue(s, 6, 1); check(s.mip0 == 1 && s.stream == 2, "mip0");
    s = withValue(s, 6, 2); check(s.mip0 == 1, "mip0 range");
    s = withValue(s, 7, 2); check(s.detail == 2 && s.mip0 == 1, "detail");
    s = withValue(s, 7, 3); check(s.detail == 2, "detail range");
    s = withValue(s, 8, 2); check(s.sharp == 2 && s.detail == 2, "sharp");
    s = withValue(s, 8, 3); check(s.sharp == 2, "sharp range");
    check(sharpBias(0) == 0.f && sharpBias(1) == -1.f && sharpBias(2) == -2.f, "sharp bias");
    s = withValue(s, 9, 2); check(s.lod == 2 && s.sharp == 2, "lod");
    s = withValue(s, 10, 1); check(s.vegetation == 1 && s.lod == 2, "vegetation");
    s = withValue(s, 11, 2); check(s.shadows == 2 && s.vegetation == 1, "shadows");
    s = withValue(s, 11, 3); check(s.shadows == 2, "shadows range");
    s = withValue(s, 12, 2); check(s.sharpen == 2 && s.shadows == 2, "sharpen");
    s = withValue(s, 13, 1); check(s.vibrance == 1 && s.sharpen == 2, "vibrance");
    s = withValue(s, 13, 3); check(s.vibrance == 1, "vibrance range");
    check(sharpenAmount(0) == 0.f && sharpenAmount(1) == 0.35f && sharpenAmount(2) == 0.7f, "sharpen amount");
    check(vibranceAmount(0) == 0.f && vibranceAmount(1) == 0.15f && vibranceAmount(2) == 0.3f, "vibrance amount");
    s = withValue(s, 14, 5); check(s.fov == 0, "fov range");
    s = withValue(s, 14, 4); check(s.fov == 4 && s.vibrance == 1, "fov");
    check(horizontalFovDegrees(0) == 0.f && horizontalFovDegrees(1) == 90.f && horizontalFovDegrees(4) == 120.f, "fov degrees");
    { const float v = verticalFromHorizontal(90.f, 16.f / 9.f); check(v > 58.6f && v < 58.8f, "vertical of 90 at 16:9"); }
    { const float v = verticalFromHorizontal(120.f, 16.f / 9.f); check(v > 88.4f && v < 88.6f, "vertical of 120 at 16:9"); }
    s = withValue(s, 15, 1); check(s.a2c == 1 && s.fov == 4, "a2c");
    s = withValue(s, 15, 2); check(s.a2c == 1, "a2c range");
    s = withValue(s, 16, 1); check(s.dof == 1 && s.a2c == 1, "dof");
    s = withValue(s, 16, 2); check(s.dof == 1, "dof range");
    s = withValue(s, 17, 1); check(s.postFinal == 1 && s.dof == 1, "post target");
    s = withValue(s, 17, 2); check(s.postFinal == 1, "post target range");
    s = withValue(s, 18, 2); check(s.density == 2 && s.postFinal == 1, "density");
    s = withValue(s, 18, 3); check(s.density == 2, "density range");
    s = withValue(s, 19, 1); check(s.world == 1 && s.density == 2, "world");
    s = withValue(s, 19, 3); check(s.world == 1, "world range");
    check(densityFactor(0) == 1.f && densityFactor(1) == 1.5f && densityFactor(2) == 2.f && worldFactor(0) == 1.f && worldFactor(2) == 2.f, "density / world factors");
    s = withValue(s, 20, 2); check(s.blood == 2 && s.world == 1, "blood");
    s = withValue(s, 20, 3); check(s.blood == 2, "blood range");
    check(bloodSize(0) == 1.f && bloodSize(1) == 1.5f && bloodSize(2) == 2.f && bloodLife(0) == 1.f && bloodLife(2) == 3.f, "blood factors");
    s = withValue(s, 21, 1); check(s.hdTextures == 1 && s.blood == 2, "hd textures");
    s = withValue(s, 21, 2); check(s.hdTextures == 1, "hd textures range");
    s = withValue(s, 22, 5); check(s.weaponFov == 5 && s.hdTextures == 1, "weapon fov");
    s = withValue(s, 22, 6); check(s.weaponFov == 5, "weapon fov range");
    s = withValue(s, 23, 1); check(s.adsSens == 1, "ads sens");
    s = withValue(s, 24, 3); check(s.adsZoom == 3, "ads zoom");
    s = withValue(s, 24, 4); check(s.adsZoom == 3, "ads zoom range");
    s = withValue(s, 25, 1); check(s.water == 1, "water");
    s = withValue(s, 25, 2); check(s.water == 1, "water range");
    check(weaponFovDegrees(0) == 0.f && weaponFovDegrees(1) == 70.f && weaponFovDegrees(5) == 110.f && weaponFovDegrees(6) == 0.f, "weapon fov degrees");
    check(adsSensFactor(0) == 1.f && adsSensFactor(1) == 0.5f && adsSensFactor(5) == 2.f && adsSensFactor(9) == 1.f, "ads sens factors");
    check(adsZoomFactor(0) == 1.f && adsZoomFactor(3) == 2.f && zoomedFov(60.f, 1.f) == 60.f, "ads zoom factors");
    {   // x2 magnification: tan(half angle) halves
        const float z = zoomedFov(60.f, 2.f);
        check(std::fabs(std::tan(z * 0.5f * 3.14159265f / 180.f) - 0.5f * std::tan(30.f * 3.14159265f / 180.f)) < 1e-4f && z < 60.f, "zoomed fov");
    }
    check(waterScale(0) == 1 && waterScale(1) == 2, "water scale");
    s = withValue(s, 26, 1); check(s.dx12 == 1 && s.water == 1, "dx12");
    s = withValue(s, 27, 1); check(s.hdr == 1, "hdr");
    s = withValue(s, 28, 5); check(s.hdrWhite == 5, "hdr white");
    s = withValue(s, 28, 7); check(s.hdrWhite == 5, "hdr white range");
    check(withValue(s, 28, 6).hdrWhite == 6, "hdr white 400");
    check(hdrPaperNits(0) == 0.f && hdrPaperNits(1) == 100.f && hdrPaperNits(3) == 200.f && hdrPaperNits(5) == 300.f && hdrPaperNits(6) == 400.f && hdrPaperNits(7) == 0.f, "hdr paper nits");
    s = withValue(s, 29, 1); check(s.route == 1 && s.hdrWhite == 5, "dlss route");
    check(withValue(s, 29, 2).route == 2, "hybrid route");
    s = withValue(s, 29, 3); check(s.route == 1, "dlss route range");
    s = withValue(s, 30, 2); check(s.contrast == 2 && s.route == 1, "contrast");
    s = withValue(s, 31, 3); check(s.saturation == 3, "saturation");
    s = withValue(s, 32, 4); check(s.exposure == 4, "exposure");
    s = withValue(s, 32, 5); check(s.exposure == 4, "exposure range");
    s = withValue(s, 33, 1); check(s.vignette == 1, "vignette");
    check(contrastAmount(0) == 0.f && contrastAmount(1) == 0.1f && contrastAmount(2) == 0.2f && contrastAmount(3) == -0.1f && contrastAmount(4) == 0.f, "contrast amount");
    check(saturationAmount(0) == 0.f && saturationAmount(2) == 0.3f && saturationAmount(3) == -0.2f, "saturation amount");
    check(exposureEv(0) == 0.f && exposureEv(1) == -0.5f && exposureEv(4) == 0.5f && exposureEv(5) == 0.f, "exposure ev");
    s = withValue(s, 34, 1); check(s.lighting == 1 && s.vignette == 1, "lighting");
    s = withValue(s, 35, 1); check(s.waterColor == 1 && s.lighting == 1, "water color");
    s = withValue(s, 35, 2); check(s.waterColor == 1, "water color range");
    { fc4menu::Settings m{}; m = withValue(m, 60, 1); check(m.mouseFix == 1 && m.waterColor == 0, "mouse fix"); m = withValue(m, 60, 2); check(m.mouseFix == 1, "mouse fix range"); }
    { fc4menu::Settings m{}; m = withValue(m, 61, 1); m = withValue(m, 62, 1); check(m.noIntro == 1 && m.sharpSights == 1 && m.mouseFix == 0, "startup videos and sights"); m = withValue(m, 62, 2); check(m.sharpSights == 1, "sights range"); }
    s = withValue(s, 57, 0); check(s.waterColor == 1 && s.lighting == 1 && s.vignette == 1 && s.exposure == 4 && s.saturation == 3 && s.contrast == 2 && s.route == 1 && s.hdrWhite == 5 && s.hdr == 1 && s.dx12 == 1 && s.water == 1 && s.adsZoom == 3 && s.adsSens == 1 && s.weaponFov == 5 && s.hdTextures == 1 && s.blood == 2 && s.world == 1 && s.density == 2 && s.postFinal == 1 && s.dof == 1 && s.a2c == 1 && s.fov == 4 && s.sharpen == 2 && s.vibrance == 1 && s.sharp == 2 && s.af == 1 && s.mode == 3 && s.preset == 3 && s.reflex == 2 && s.counter == 2 && s.stream == 2 && s.mip0 == 1 && s.detail == 2 && s.lod == 2 && s.vegetation == 1 && s.shadows == 2, "unknown row");
    check(groupFactor(Group::Lod, 0, 0) == 1.f && groupFactor(Group::Lod, 1, 0) == 0.7f && groupFactor(Group::Lod, 2, 0) == 0.5f &&
        groupFactor(Group::Lod, 2, 1) == 1.f && groupFactor(Group::Lod, 1, 1) == 1.f, "lod factor (kill scale kept)");
    check(groupFactor(Group::Vegetation, 2, 0) == 0.3f && groupFactor(Group::Vegetation, 3, 0) == 1.f, "vegetation factor");
    check(groupFactor(Group::Shadows, 2, 0) == 1.f && groupFactor(Group::Shadows, 1, 1) == 2.f && groupFactor(Group::Shadows, 2, 2) == 5.f &&
        groupFactor(Group::Shadows, 2, 3) == 3.f && groupFactor(Group::Shadows, 0, 2) == 1.f, "shadow factor");
    check(detailScale(0) == 1 && detailScale(1) == 2 && detailScale(2) == 3, "detail scale");
    check(streamBudget(0) == 0.f && streamBudget(1) == 0.006f && streamBudget(2) == 0.012f, "stream budget");
    s = withValue(s, 1, -1); check(s.preset == 3, "negative");
    s = withValue(s, 36, 1);
    s = withValue(s, 37, 2);
    check(s.nrEnhanced == 1 && s.nrMotor == 2, "independent NR choices");
    s = withValue(s, 38, 1);
    s = withValue(s, 39, 0);
    s = withValue(s, 40, 2);s = withValue(s, 41, 1);
    check(ourRow(0x7E29,&row)&&row==40&&ourRow(0x7E2A,&row)&&row==41&&s.nrHybrid==2&&s.latewarpHybrid==1,"hybrid preferences");
    check(ourRow(0x7E2B,&row)&&row==42&&ourRow(0x7E2C,&row)&&row==43&&ourRow(0x7E2D,&row)&&row==44,"NR guard IDs");
    check(s.nrStrength==4&&s.nrLimit==6&&s.nrHighlights==2,"Pass 281 guard defaults");
    s=withValue(s,42,3);s=withValue(s,43,2);s=withValue(s,44,0);
    check(s.nrStrength==3&&s.nrLimit==2&&s.nrHighlights==0&&withValue(s,42,5).nrStrength==3&&withValue(s,43,7).nrLimit==2&&withValue(s,44,4).nrHighlights==0&&withValue(s,44,3).nrHighlights==3,"NR guard limits");
    check(withValue(s,43,4).nrLimit==4&&withValue(s,43,5).nrLimit==5&&withValue(s,43,6).nrLimit==6,"extended NR limits preserve row ID");
    s=withValue(s,43,6); // includes persisted 100% in round-trip below
    check(ourRow(0x7E2E,&row)&&row==45&&ourRow(0x7E32,&row)&&row==49,"photometric IDs");
    check(s.nrPhotometric==0&&s.nrModelIntensity==4&&s.nrModelStructure==2&&s.nrModelTone==3&&s.nrModelSkin==0,"Pass 281 model defaults");
    s=withValue(withValue(withValue(withValue(withValue(s,45,1),46,3),47,2),48,1),49,5);
    check(s.nrPhotometric==1&&s.nrModelIntensity==3&&s.nrModelStructure==2&&s.nrModelTone==1&&s.nrModelSkin==5,"independent model choices");
    check(ourRow(0x7E33,&row)&&row==50&&ourRow(0x7E35,&row)&&row==52,"photo transfer IDs");
    check(s.nrWhitePoint==1&&s.nrDetailTransfer==4&&s.nrColorTransfer==4,"Pass 281 photo defaults");
    s=withValue(withValue(withValue(s,50,0),51,3),52,0);
    s=withValue(s,50,1);
    check(s.nrWhitePoint==1&&s.nrDetailTransfer==3&&s.nrColorTransfer==0,"independent photo controls");
    check(ourRow(0x7E36,&row)&&row==53&&s.nrResolution==1,"NR work extent ID/default");
    s=withValue(s,53,0);check(s.nrResolution==0,"NR work extent independent");
    s=withValue(s,53,1);
    check(ourRow(0x7E37,&row)&&row==54&&s.nrModelPreset==0,"NR preset ID/default");
    s=withValue(s,54,2);check(s.nrModelPreset==2,"NR preset persists");
    check(ourRow(0x7E38,&row)&&row==55&&ourRow(0x7E39,&row)&&row==56,"NR execution IDs");
    check(s.nrDeferredPre==0&&s.nrPasses==0,"NR execution defaults");
    s=withValue(withValue(s,55,1),56,1);check(s.nrDeferredPre==1&&s.nrPasses==1,"NR execution persists");
    check(s.latewarpEnhanced == 1 && s.latewarpMotor == 0 && s.nrMotor == 2, "independent Latewarp choices");
    check(withValue(s, 38, 2).latewarpEnhanced == 1 && withValue(s, 39, 1).latewarpMotor == 1, "Latewarp ranges");
    check(withValue(s, 36, 3).nrEnhanced == 1 && withValue(s, 37, -1).nrMotor == 2, "NR ranges");
    {
        char saved[4096]{};
        fc4menu::Settings loaded{};
        const auto n = formatSettings(s, saved, sizeof(saved));
        check(n && parseSettings(saved, n, loaded) == kRows && sameSettings(s, loaded), "mixed NR preferences round trip");
        const char old[] = "dlss_route=1\n";
        fc4menu::Settings migrated{};
        check(parseSettings(old, sizeof(old)-1, migrated)==1 && migrated.route==1 &&
            migrated.nrEnhanced==0 && migrated.nrMotor==0 && migrated.latewarpEnhanced==0 && migrated.latewarpMotor==0 && migrated.nrHybrid==0 && migrated.latewarpHybrid==0 && migrated.nrStrength==4 && migrated.nrLimit==6 && migrated.nrHighlights==2, "legacy INI defaults NR and Latewarp off, Pass 281 guard");
    }
    // Every row independently round-trips, so schema order swaps are caught.
    for (int i = 0; i < kRows; ++i) {
        fc4menu::Settings base{};
        const auto changed = withValue(base, i, (i == 3 || (i >= 42 && i < 57)) ? 0 : 1);
        char text[4096]{};
        const auto n = formatSettings(changed, text, sizeof(text));
        fc4menu::Settings loaded{};
        check(n && parseSettings(text, n, loaded) == kRows && sameSettings(changed, loaded), "all settings round trip");
        check(!formatSettings(changed, text, 3), "short buffer rejected");
    }
    {
        fc4menu::Settings loaded{};
        const char sample[] = "\xef\xbb\xbf; old file\r\n\r\n dlss_route = 1 \r\nweapon_fov=5\ncontrast=999999999999\nreflex=2junk\n";
        check(parseSettings(sample, sizeof(sample)-1, loaded) == 2 &&
            loaded.route == 1 && loaded.weaponFov == 5 && loaded.contrast == 0 && loaded.reflex == 0, "BOM whitespace malformed values");
        const char embedded[] = {'f','o','v','=','4',0,'x'};
        check(parseSettings(embedded, sizeof(embedded), loaded) == 0 && loaded.fov == 0, "embedded NUL refused");
    }
    {   // Pass 279: locked rows follow the other current settings.
        fc4menu::Settings q{}; q.mode = 1;
        check(!lockReason(q, 1, false) && !lockReason(q, 29, false) && !lockReason(q, 57, false) && !lockReason(q, 58, false) && !lockReason(q, 59, false), "quality: preset, route, dot, exposure, sparks usable");
        check(lockReason(q, 27, true) && lockReason(q, 28, true), "hdr rows need dx12");
        q.dx12 = 1; check(!lockReason(q, 27, true) && lockReason(q, 28, true), "hdr white needs hdr");
        q.hdr = 1; check(!lockReason(q, 28, true), "hdr white usable");
        check(lockReason(q, 38, true) && lockReason(q, 39, true) && lockReason(q, 41, true), "frame warp: hdr on locks all");
        { auto w = q; w.hdr = 0; check(!lockReason(w, 38, true) && lockReason(w, 39, true) && lockReason(w, 41, true), "frame warp: enhanced row live");
          const auto sdr = w;
          w = sdr; w.route = 1; check(lockReason(w, 38, true) != nullptr, "frame warp: enhanced method only");
          w = sdr; w.hdr = 1; check(lockReason(w, 38, true) != nullptr, "frame warp: sdr only");
          w = sdr; w.nrEnhanced = 1; check(lockReason(w, 38, true) != nullptr, "frame warp: without nr");
          w = sdr; w.mode = 0; w.route = 1; check(!lockReason(w, 38, true), "frame warp: dlaa ignores route");
          w = sdr; w.mode = 5; check(lockReason(w, 38, true) != nullptr, "frame warp: not in mode off"); }
        for (int r : {36, 37, 40, 42, 45, 50, 56}) check(lockReason(q, r, false) != nullptr, "nr rows need the nr build");
        check(!lockReason(q, 36, true) && lockReason(q, 37, true) && lockReason(q, 40, true), "enhanced method owns nr row");
        check(lockReason(q, 42, true) && lockReason(q, 45, true), "nr off locks its settings");
        q.nrEnhanced = 1;
        check(!lockReason(q, 42, true) && !lockReason(q, 44, true) && !lockReason(q, 45, true) && !lockReason(q, 46, true) && !lockReason(q, 54, true), "nr pre: guard, method, model usable");
        check(!lockReason(q, 50, true) && !lockReason(q, 55, true) && lockReason(q, 53, true), "photometric (auto) pre");
        q.nrPhotometric = 1; check(lockReason(q, 50, true) && !lockReason(q, 47, true), "classic locks photometric rows only");
        q.nrPhotometric = 0;
        q.nrEnhanced = 2; check(!lockReason(q, 53, true) && lockReason(q, 55, true), "photometric post");
        q.route = 1; check(lockReason(q, 36, true) && !lockReason(q, 37, true) && lockReason(q, 42, true), "motor method row");
        check(lockReason(q, 58, true) && lockReason(q, 59, true), "Pass 283: motor (SDR) locks exposure and sparks");
        q.nrMotor = 1; check(!lockReason(q, 42, true) && lockReason(q, 45, true) && !lockReason(q, 46, true) && lockReason(q, 50, true), "motor keeps classic, model rows usable");
        q.route = 2; check(!lockReason(q, 40, true) && lockReason(q, 37, true), "hybrid method row");
        check(lockReason(q, 58, true) && !lockReason(q, 59, true), "Pass 283: hybrid keeps DLSS auto exposure");
        fc4menu::Settings dlaa{}; dlaa.route = 1;
        check(lockReason(dlaa, 29, true) && !lockReason(dlaa, 36, true) && lockReason(dlaa, 37, true), "dlaa: route locked, enhanced nr row");
        fc4menu::Settings off{}; off.mode = 5;
        for (int r : {1, 16, 17, 29, 33, 36, 58, 59}) check(lockReason(off, r, true) != nullptr, "mode off locks dlss rows");
        check(!lockReason(off, 57, true), "Pass 283: aim dot in mode off");
        for (int r : {0, 2, 3, 12, 13, 14, 26, 30}) check(!lockReason(off, r, true), "mode off keeps the others");
        for (int r = 0; r < kRows; ++r) { const auto* w = lockReason(off, r, false); check(!w || (w[0] && std::wcslen(w) < 120), "short reasons"); }
        {   // Pass 293: frame generation row 63.
            fc4menu::Settings g{}; g.mode = 1; g.frameGen = 1;
            check(lockReason(g, 63, false) && !frameGenActive(g), "frame gen needs dx12");
            g.dx12 = 1; check(!lockReason(g, 63, false) && frameGenActive(g), "frame gen on dx12 sdr");
            g.latewarpEnhanced = 1; check(lockReason(g, 38, true) != nullptr, "frame warp locked by frame gen");
            auto h = g; h.hdr = 1; check(lockReason(h, 63, false) && !frameGenActive(h) && !lockReason(h, 38, true) == false, "frame gen sdr only");
            h = g; h.route = 1; check(lockReason(h, 63, false) != nullptr, "frame gen enhanced method only");
            h = g; h.mode = 0; h.route = 1; check(!lockReason(h, 63, false), "frame gen dlaa ignores route");
            h = g; h.mode = 5; check(lockReason(h, 63, false) != nullptr, "frame gen not in mode off");
            h = g; h.nrEnhanced = 2; check(lockReason(h, 63, false) != nullptr, "frame gen without nr");
            h = g; h.frameGen = 0; h.latewarpEnhanced = 1; check(!lockReason(h, 38, true), "frame warp free when frame gen off");
        }
        check(aimDotSize(0, 2160) == 0 && aimDotSize(1, 2160) == 3 && aimDotSize(2, 1080) == 5 && aimDotSize(3, 2160) == 0, "aim dot sizes");
    }
    {   // Pass 292: English menu. Every lock reason has its English line, the
        // table has one line per French string, French stays French.
        bool all = true;
        for (int mode = 0; mode <= 5; ++mode) for (int route = 0; route <= 2; ++route)
        for (int screen = 0; screen < 4; ++screen) for (int nr = 0; nr < 27; ++nr) for (int ph = 0; ph <= 1; ++ph) {
            fc4menu::Settings s{}; s.mode = mode; s.route = route; s.dx12 = screen & 1; s.hdr = screen >> 1;
            s.nrEnhanced = nr % 3; s.nrMotor = nr / 3 % 3; s.nrHybrid = nr / 9; s.nrPhotometric = ph;
            for (int r = 0; r < kRows; ++r) for (bool build : {false, true}) {
                const wchar_t* w = lockReason(s, r, build);
                if (w && translate(w, true) == w) { all = false; std::printf("untranslated reason row %d\n", r); }
            }
        }
        check(all, "every lock reason translated");
        bool unique = true, ascii = true;
        for (unsigned i = 0; i < kTextCount; ++i) {
            for (unsigned j = i + 1; j < kTextCount; ++j) if (std::wcscmp(kText[i].fr, kText[j].fr) == 0) unique = false;
            for (const wchar_t* c = kText[i].en; *c; ++c) if (*c > 0x7e && *c != 0xb0) ascii = false;
            if (!kText[i].en[0] || std::wcscmp(kText[i].fr, kText[i].en) == 0) ascii = false;
        }
        check(unique, "one english line per french string");
        check(ascii, "english lines are plain and differ from french");
        const wchar_t* fr = L"D\u00e9sactiv\u00e9";
        check(translate(fr, false) == fr && std::wcscmp(translate(fr, true), L"Off") == 0, "french kept, english shown");
        check(std::wcscmp(translate(L"DLAA", true), L"DLAA") == 0 && translate(nullptr, true) == nullptr, "names unchanged");
        check(!englishFor("fr-FR") && !englishFor("FR") && !englishFor("French") && !englishFor("fr-0x040c") && !englishFor(""), "french game");
        check(englishFor("en-US") && englishFor("de-DE") && englishFor("xx-0x0409") && englishFor("English"), "other languages in english");
    }
    {   // Pass 288: karma meter rank loop (FC64 0x12c2b10), owner's table from the 19:49 dump.
        using namespace fc4karma;
        const int32_t t[8] = {1000, 2200, 3600, 5200, 7000, 9000, 12000, 16000};
        check(step(t, 8, 0) == 1000 && step(t, 8, 7) == 4000 && step(t, 8, 8) == 0 && remaining(t, 8, 0) == 16000 && remaining(t, 8, 7) == 4000, "karma steps");
        // The dump: popup off, loss 50, points below 50: the game's own loop never ends.
        check(!simulate(30, -50, 2, t, 8), "karma: unguarded loss above the points hangs");
        check(!simulate(3990, 50, 7, t, 8), "karma: unguarded gain past the last rank hangs");
        Decision d = decide(300, -50, 2, t, 8); check(d.action == Action::none, "karma: loss below the points unchanged");
        d = decide(50, -50, 2, t, 8); check(d.action == Action::none && d.target == 0, "karma: loss equal to the points unchanged");
        d = decide(30, -50, 2, t, 8); check(d.action == Action::setPoints && d.target == 0 && uint32_t(d.points - 50u) == 0u, "karma: loss above the points empties the bar");
        uint32_t p = 0, r = 0;
        check(simulate(d.points, -50, 2, t, 8, &p, &r) && p == 0 && r == 2, "karma: guarded loss keeps the rank");
        d = decide(900, 500, 0, t, 8); check(d.action == Action::none && simulate(900, 500, 0, t, 8, &p, &r) && r == 1 && p == 400, "karma: gain crosses a rank");
        d = decide(3990, 50, 7, t, 8); check(d.action == Action::setPoints && d.target == 3999 && simulate(d.points, 50, 7, t, 8, &p, &r) && r == 7 && p == 3999, "karma: gain past the last rank fills the bar");
        check(decide(0xfffe88ceu, -50, 2, t, 8).target == 0, "karma: already broken points count as 0");
        check(decide(10, -50, 8, t, 8).action == Action::none && simulate(10, -50, 8, t, 8), "karma: past the last rank the game skips");
        const int32_t flat[3] = {0, 0, 0};
        check(decide(0, 0, 0, flat, 3).action == Action::skip && !simulate(0, 0, 0, flat, 3), "karma: table without steps is skipped");
        // Every rank, points and change: guarded never hangs, never changes a finite case.
        bool all = true, kept = true;
        for (uint32_t rank = 0; rank <= 8; ++rank)
            for (uint32_t pts = 0; pts < 4200; pts += 37)
                for (int32_t delta = -20000; delta <= 20000; delta += 173) {
                    const Decision g = decide(pts, delta, rank, t, 8);
                    const uint32_t start = g.action == Action::setPoints ? g.points : pts;
                    if (!simulate(start, delta, rank, t, 8)) all = false;
                    const int64_t after = int64_t(pts) + delta;
                    if (rank < 8 && after >= 0 && after < remaining(t, 8, rank) && g.action != Action::none) kept = false;
                }
        check(all, "karma: guarded loop always ends");
        check(kept, "karma: guard leaves every finite case to the game");
    }
    std::printf(failures ? "enhanced_menu_test failed\n" : "enhanced_menu_test passed\n");
    return failures ? 1 : 0;
}
