#include "material_screen_dependencies.hpp"
#include <string>
#include <cstdio>
using namespace fc4native;

int main(){
    {
        const std::string header="ps_4_0\ndcl_input_ps_siv linear noperspective v0.xy, position\ndcl_temps 4\ndcl_output o0.xyzw\n";
        const std::string parity="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\n";
        const std::string finish="movc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\nret\n";
        NativeParityDiagnostic parityDiagnostic{};
        if(!materialNativeParity(header+parity+finish,0,&parityDiagnostic)||parityDiagnostic.line)return 9;
        if(materialNativeParity(header+parity+"mov o0.xy, v0.xyxx\n"+finish,0,&parityDiagnostic)||
           !parityDiagnostic.line||std::string_view(parityDiagnostic.opcode.data())!="mov")return 14;
        if(materialNativeParity(header+parity+"mov o0.xy, v0.xyxx\n"+finish,0)||
           materialNativeParity(header+parity+"itof o0.xy, r0.xyxx\n"+finish,0)||
           materialNativeParity(header+parity+"mov o0.xy, r1.xyxx\n"+finish,0)||
           materialNativeParity(header+"ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(3, 1, 0, 0)\nieq r2.x, r1.x, r1.y\n"+finish,0)||
           materialNativeParity(header+"ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.x\n"+finish,0)||
           materialNativeParity(header+parity+"mov r3.x, cb0[53].x\n"+finish,0)||
           materialNativeParity(header+parity+"if_nz r2.x\nendif\n"+finish,0))return 10;
        auto sampleHeader=header;sampleHeader.replace(sampleHeader.find("noperspective"),13,"noperspective sample");
        if(materialNativeParity(sampleHeader+parity+finish,0))return 11;
        auto sm41=header;sm41.replace(0,6,"ps_4_1");
        if(!materialNativeParity(sm41+parity+finish,0))return 12;
        auto centroidHeader=header;centroidHeader.insert(centroidHeader.find(" v0.xy")," centroid");
        if(!materialNativeParity(centroidHeader+parity+finish,0,&parityDiagnostic)||!parityDiagnostic.centroid)return 15;
        // Metal motif reported by the owner: both the AND and IEQ
        // overwrite their input registers. Read the old lanes before
        // writing the destination. This is a synthetic motif, not the
        // complete original f20a17ba DXBC or a raster admission.
        const std::string metalMotif="ftoi r0.xy, v0.xyxx\nand r0.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r0.x, r0.x, r0.y\n";
        const std::string metalFinish="movc o0.y, r0.x, l(1), l(0)\nret\n";
        if(!materialNativeParity(centroidHeader+metalMotif+metalFinish,0,&parityDiagnostic)||parityDiagnostic.line)return 21;
        auto strictChroma=[&](const std::string& code){return materialNativeParity(code,0,&parityDiagnostic,false,32,3,true);};
        if(!strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\n"+metalFinish))return 160;
        // Original Metal's in-place IEQ is followed by a Y overwrite
        // before MOVC. Test scalar and broadcast selector spelling.
        if(!strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmovc o0.y, r0.xxxx, l(1), l(0)\nret\n"))return 161;
        if(strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmov o0.y, l(0)\nret\n")||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmovc o1.y, r0.x, l(1), l(0)\nret\n")||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmovc o0.y, r1.x, l(1), l(0)\nret\n"))return 162;
        if(strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nitof o1.x, r0.x\n"+metalFinish)||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmovc o0.y, r0.x, r0.x, l(0)\nret\n")||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\ndiscard_nz r0.x\n"+metalFinish))return 163;
        if(strictChroma(centroidHeader+"mov o0.y, l(0)\n"+metalMotif+"mov r0.y, l(0)\n"+metalFinish)||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmovc o0.y, r0.x, l(1), l(0)\nmov o0.xy, l(0)\nret\n"))return 164;
        if(strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\nmov r0.x, l(0)\n"+metalFinish)||
           strictChroma(centroidHeader+metalMotif+"mov r0.y, l(0)\n"+metalMotif+"mov r0.y, l(0)\n"+metalFinish))return 165;
        if(materialNativeParity(centroidHeader+metalMotif+"itof o0.x, r0.y\n"+metalFinish,0,&parityDiagnostic)||
           std::string_view(parityDiagnostic.opcode.data())!="itof")return 22;
        // Exact low-bit parity despite split conversion and register allocation.
        const std::string splitAxes="ftou r0.z, v0.x\nftoi r1.w, v0.y\n"
            "mov r2.x, r0.z\nmov r2.y, r1.w\n"
            "or r2.x, r2.x, l(0x00000002)\nxor r2.y, r2.y, l(4)\n"
            "and r3.w, r2.x, l(1)\nand r3.z, r2.y, l(1)\nieq r0.x, r3.z, r3.w\n"
            "mov r1.x, r0.x\nmovc o0.y, r1.x, l(1), l(0)\nret\n";
        if(!strictChroma(centroidHeader+splitAxes))return 230;
        auto altered=splitAxes;
        altered.replace(altered.find("l(4)"),4,"l(3)");
        if(strictChroma(centroidHeader+altered))return 231;
        altered=splitAxes;altered.replace(altered.find("l(4)"),4,"l(4.0)");
        if(strictChroma(centroidHeader+altered))return 232;
        altered=splitAxes;altered.replace(altered.find("l(4)"),4,"l(4294967296)");
        if(strictChroma(centroidHeader+altered))return 233;
        altered=splitAxes;altered.replace(altered.find("ieq r0.x, r3.z, r3.w"),20,"ieq r0.x, r3.z, r3.z");
        if(strictChroma(centroidHeader+altered))return 234;
        altered=splitAxes;altered.insert(altered.find("and r3.w"),"itof o1.x, r2.x\n");
        if(strictChroma(centroidHeader+altered))return 235;
        altered=splitAxes;altered.insert(altered.find("movc"),"mov o1.x, r1.x\n");
        if(strictChroma(centroidHeader+altered))return 236;
        altered=splitAxes;altered.replace(altered.find("or r2.x"),2,"add");
        if(strictChroma(centroidHeader+altered))return 237;
        const std::string lanes="ftoi r0.yw, v0.xxxy\nand r1.yw, r0.yyyw, l(0, 1, 0, 1)\nieq r2.x, r1.y, r1.w\n";
        if(!materialNativeParity(centroidHeader+lanes+finish,0))return 16;
        const std::string badLanes="ftoi r0.yw, v0.xxxy\nand r1.yw, r0.yyyw, l(1, 0, 1, 1)\nieq r2.x, r1.y, r1.w\n";
        if(materialNativeParity(centroidHeader+badLanes+finish,0))return 17;
        const std::string noiseDecl="dcl_constantbuffer CB0[53], immediateIndexed\ndcl_resource_texture2d (float,float,float,float) t0\ndcl_sampler s0, mode_default\n";
        const std::string noise="mul r3.xy, v0.xyxx, cb0[52].zwzz\nmul r3.xy, r3.xyxx, l(12.000000, 8.000000, 0.000000, 0.000000)\nsample r3.xyzw, r3.xyxx, t0.xyzw, s0\ndiscard_nz r3.x\n";
        if(!materialNativeParity(centroidHeader+noiseDecl+noise+parity+finish,0,&parityDiagnostic)||!parityDiagnostic.dither)return 18;
        // Exact threshold chain from five owner dither PS disassemblies.
        const std::string threshold="mul r3.xy, v0.xyxx, cb0[52].zwzz\n"
            "mul r3.xy, r3.xyxx, l(12.000000, 8.000000, 0.000000, 0.000000)\n"
            "sample r3.xyzw, r3.xyxx, t0.xyzw, s0\n"
            "mad r3.x, r3.x, cb2[0].x, cb2[0].y\nround_ne r3.x, r3.x\n"
            "add r3.x, r3.x, -cb2[0].z\nlt r3.x, r3.x, l(0.000000)\ndiscard_nz r3.x\n";
        const auto checkNoise=[&](const std::string& body){
            return strictChroma(centroidHeader+noiseDecl+body+metalMotif+"mov r0.y, l(0)\n"+metalFinish);
        };
        if(!checkNoise(threshold))return 166;
        if(checkNoise(threshold+"mov o1.x, r3.x\n")||checkNoise(threshold+"mov o1.x, r3.y\n"))return 167;
        auto wrong=threshold;wrong.replace(wrong.find("discard_nz"),10,"discard_z");
        if(checkNoise(wrong))return 168;
        wrong=threshold;wrong.replace(wrong.find("cb2[0].z"),8,"cb1[0].z");
        if(checkNoise(wrong))return 169;
        wrong=threshold;wrong.erase(wrong.find("discard_nz"));
        if(checkNoise(wrong))return 170;
        if(materialNativeParity(centroidHeader+noiseDecl+"mul r3.xy, v0.xyxx, cb0[52].zwzz\nmov o0.xy, r3.xyxx\n"+parity+finish,0))return 19;
        if(materialNativeParity(centroidHeader+noiseDecl+"mul r3.xy, v0.xyxx, cb0[53].zwzz\n"+noise+parity+finish,0))return 20;
    }
    // Match the exact two supported sampling opcode spellings, without
    // allowing native-grid LOD, alternate dimensions, comparison samplers
    // or raw position escape.
    const std::string decl="ps_5_0\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_constantbuffer CB0[53], immediateIndexed\ndcl_resource_texture2d (float,float,float,float) t2\ndcl_sampler s3, mode_default\ndcl_temps 4\ndcl_output o0.xyzw\n";
    const std::string grid="mul r3.xy, v0.xyxx, cb0[52].zwzz\nmul r3.xy, r3.xyxx, l(12.000000, 8.000000, 0.000000, 0.000000)\n";
    const std::string rest="discard_nz r3.x\nftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\nmovc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\nret\n";
    const std::string typed="sample_indexable(texture2d)(float,float,float,float)";
    const std::string operands=" r3.xyzw, r3.xyxx, t2.xyzw, s3\n";
    NativeParityDiagnostic d{};
    for(const auto& op:{std::string("sample"),typed}){
        if(!materialNativeParity(decl+grid+op+operands+rest,0,&d)||!d.centroid||!d.dither||d.line)return 30;
        if(materialNativeParity(decl+grid+op+" r3.xyzw, r3.yxxx, t2.xyzw, s3\n"+rest,0))return 31;
        if(materialNativeParity(decl+grid+op+" r3.xyzw, r3.xyxx, t1.xyzw, s3\n"+rest,0))return 32;
        if(materialNativeParity(decl+grid+op+" r3.xyzw, r3.xyxx, t2.xyzw, s2\n"+rest,0))return 33;
        if(materialNativeParity(decl+grid+op+" r3.xyzw, v0.xyxx, t2.xyzw, s3\n"+rest,0))return 34;
        if(materialNativeParity(decl+grid+"mov o0.xy, r3.xyxx\n"+op+operands+rest,0))return 35;
        auto comparison=decl;
        comparison.replace(comparison.find("mode_default"),12,"mode_comparison");
        if(materialNativeParity(comparison+grid+op+operands+rest,0))return 36;
        auto wrongType=decl;
        wrongType.replace(wrongType.find("dcl_resource_texture2d"),22,"dcl_resource_texture3d");
        if(materialNativeParity(wrongType+grid+op+operands+rest,0))return 37;
    }
    if(materialNativeParity(decl+grid+"sample_l_indexable(texture2d)(float,float,float,float) r3.xyzw, r3.xyxx, t2.xyzw, s3, l(0.0)\n"+rest,0))return 38;
    if(materialNativeParity(decl+grid+"sample_indexable(texture3d)(float,float,float,float)"+operands+rest,0))return 39;
    if(materialNativeParity(decl+grid+typed+" r3.xyzw, r3.xyxx, t2[r0.x].xyzw, s3\n"+rest,0))return 40;
    if(materialNativeParity(decl+grid+typed+operands+"mov r0.x, cb0[53].x\n"+rest,0))return 41;
    {
        // Independent parallax LOD motif from the owner's SM4.1 blocker.
        // Synthetic regression only: the original also contains branches.
        const std::string h="ps_4_1\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_input_ps linear v2.xy\ndcl_resource_texture2d (float,float,float,float) t3\ndcl_sampler s3, mode_default\ndcl_temps 6\ndcl_output o0.xyzw\n";
        const std::string prep="mov r0.xy, v2.xyxx\n";
        const std::string p="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\n";
        const std::string f="movc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\nret\n";
        const std::string lod="lod r0.z, r0.xyxx, t3.x, s3\n";
        if(!materialNativeParity(h+prep+lod+p+f,0,&d)||d.dither||d.line)return 140;
        if(materialNativeParity(h+prep+"lod r0.z, v0.xyxx, t3.x, s3\n"+p+f,0,&d)||
           std::string_view(d.opcode.data())!="lod")return 141;
        if(materialNativeParity(h+p+lod+f,0))return 142;
        if(materialNativeParity(h+prep+"lod r0.z, r0.xyxx, t2.x, s3\n"+p+f,0)||
           materialNativeParity(h+prep+"lod r0.z, r0.xyxx, t3.x, s2\n"+p+f,0)||
           materialNativeParity(h+prep+"lod r0.z, r0.xyxx, t3[r0.x].x, s3\n"+p+f,0))return 143;
        if(!materialNativeParity(h+prep+"lod r0.zw, r0.xyxx, t3.x, s3\n"+p+f,0)||
           !materialNativeParity(h+prep+"lod r0.zw, r0.xyxx, t3.xyzw, s3\n"+p+f,0)||
           !materialNativeParity(h+prep+"lod r0.zw, r0.xyxx, t3, s3\n"+p+f,0)||
           !materialNativeParity(h+prep+"lod r0.zw, r0.xyxx, t3.yx, s3\n"+p+f,0))return 144;
        if(materialNativeParity(h+prep+"lod o0.z, r0.xyxx, t3.xyzw, s3\n"+p+f,0)||
           materialNativeParity(h+prep+"lod r0.zw, r0.xyxx, t3.xyzq, s3\n"+p+f,0))return 149;
        if(materialNativeParity(h+prep+"loop\n"+lod+"break\nendloop\n"+p+f,0))return 145;
        auto comparison=h;comparison.replace(comparison.find("mode_default"),12,"mode_comparison");
        if(materialNativeParity(comparison+prep+lod+p+f,0))return 146;
        if(materialNativeParity(decl+grid+"lod r0.z, r3.xyxx, t2.x, s3\n"+rest,0))return 147;
    }
    {
        const std::string h="ps_4_1\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_temps 5\ndcl_output o0.xyzw\n";
        const std::string p="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\n";
        const std::string f="movc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\nret\n";
        const std::string init="mov r4.x, l(2)\n";
        const std::string loop="loop\niadd r4.x, r4.x, l(-1)\nbreakc_z r4.x\nendloop\n";
        const std::string clear="mov r0.xy, l(0)\nmov r1.xy, l(0)\n";
        if(!materialNativeParity(h+p+init+loop+f,0,&d)||!d.structuredLoop||d.line)return 50;
        if(!materialNativeParity(h+init+loop+p+f,0,&d)||!d.structuredLoop)return 51;
        if(!materialNativeParity(h+"loop\n"+p+clear+"break\nendloop\n"+f,0,&d)||!d.structuredLoop)return 52;
        if(!materialNativeParity(h+p+"loop\nbreakc_nz r2.x\nbreak\nendloop\n"+f,0))return 53;
        // Early exit must not lend evidence from a later path.
        if(materialNativeParity(h+init+"loop\nbreakc_z r4.x\n"+p+clear+"break\nendloop\n"+f,0))return 54;
        // A changed tag cannot cross an exit or a backedge. A second
        // iteration must never see a raw value as an untracked value.
        if(materialNativeParity(h+p+init+"loop\nbreakc_z r4.x\nftoi r3.xy, v0.xyxx\nendloop\n"+f,0))return 55;
        if(materialNativeParity(h+p+init+"loop\nmov o0.x, r3.x\nftoi r3.xy, v0.xyxx\nbreakc_z r4.x\nendloop\n"+f,0))return 56;
        if(materialNativeParity(h+p+init+"loop\nmov r0.x, l(0)\nbreakc_z r4.x\nendloop\n"+f,0))return 57;
        if(materialNativeParity(h+p+"loop\nbreakc_nz r0.x\nendloop\n"+f,0))return 58;
        if(materialNativeParity(h+p+"loop\nbreakc_nz v0.x\nendloop\n"+f,0))return 59;
        if(materialNativeParity(h+p+"loop\nbreakc_nz cb0[53].x\nendloop\n"+f,0))return 60;
        if(materialNativeParity(h+p+"loop\nbreakc_nz r2.xx\nendloop\n"+f,0))return 61;
        if(materialNativeParity(h+p+"loop\nloop\nbreak\nendloop\nbreak\nendloop\n"+f,0))return 62;
        if(materialNativeParity(h+p+"loop\nendloop\n"+f,0))return 63;
        if(materialNativeParity(h+p+"loop\nbreak\nmov r3.x, l(0)\nendloop\n"+f,0))return 64;
        if(materialNativeParity(h+p+"loop\n"+f,0))return 65;
        if(materialNativeParity(h+p+"break\n"+f,0)||materialNativeParity(h+p+"endloop\n"+f,0))return 66;
        if(materialNativeParity(h+p+"loop\nif_nz r2.x\nbreak\nendif\nendloop\n"+f,0))return 67;
        if(materialNativeParity(h+p+"loop\ncontinue\nbreak\nendloop\n"+f,0))return 68;
        if(materialNativeParity(decl+"loop\n"+grid+typed+operands+"break\nendloop\n"+rest,0))return 69;
        if(!materialNativeParity(h+p+f,0,&d)||d.structuredLoop||d.structuredBranch)return 70;
        // Parallax-style conditional break before any grid conversion.
        const std::string conditional="loop\niadd r4.x, r4.x, l(-1)\nif_nz r4.x\nmov r3.x, r4.x\nbreak\nendif\nmov r3.x, r4.x\nendloop\n";
        if(!materialNativeParity(h+init+conditional+p+f,0,&d)||!d.structuredLoop||!d.structuredBranch||d.line)return 150;
        const std::string arms="if_z r4.x\nmov r3.x, l(1)\nelse\nmov r3.x, l(0)\nendif\n";
        if(!materialNativeParity(h+init+arms+p+f,0,&d)||d.structuredLoop||!d.structuredBranch)return 151;
        if(materialNativeParity(h+init+"if_nz v0.x\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz cb0[53].x\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz r4.xx\nendif\n"+p+f,0))return 152;
        if(materialNativeParity(h+init+"if_nz r4.x\n"+p+"endif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz r4.x\nelse\nmov r3.xy, v0.xyxx\nendif\n"+p+f,0))return 153;
        if(materialNativeParity(h+init+"if_nz r4.x\nif_z r4.x\nendif\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz r4.x\nelse\nelse\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"else\n"+p+f,0)||
           materialNativeParity(h+init+"endif\n"+p+f,0))return 154;
        if(materialNativeParity(h+init+"loop\nif_nz r4.x\nbreak\nmov r3.x, l(0)\nendif\nendloop\n"+p+f,0)||
           materialNativeParity(h+init+"loop\nif_nz r4.x\nbreak\nendloop\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"loop\nif_nz r4.x\nbreakc_z r4.x\nendif\nendloop\n"+p+f,0))return 155;
        if(materialNativeParity(h+init+"if_nz r4.x\nbreak\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz r4.x\nret\nendif\n"+p+f,0)||
           materialNativeParity(h+init+"if_nz r4.x\n"+f,0))return 156;
        if(materialNativeParity(h+p+clear+init+arms+f,0))return 157;
        if(materialNativeParity(decl+grid+"if_nz r0.x\nendif\n"+typed+operands+rest,0)||
           materialNativeParity(decl+grid+typed+operands+"if_nz r0.x\nendif\n"+rest,0))return 158;
    }
    {
        const std::string h="ps_4_0\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_input_ps linear v5.xy\ndcl_constantbuffer CB0[54], immediateIndexed\ndcl_temps 5\ndcl_output o0.xyzw\ndcl_output o4.xy\n";
        const std::string p="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\nmovc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\n";
        const std::string sub="add r3.xy, v0.xyxx, -cb0[53].xyxx\n";
        const std::string norm="mul r3.xy, r3.xyxx, cb0[52].zwzz\n";
        const std::string term="add o4.xy, v5.xyxx, -r3.xyxx\n";
        const std::string f="ret\n";
        auto mixed=[&](const std::string& code){return materialNativeParity(code,0,&d,true);};
        if(!mixed(h+p+sub+norm+term+f)||!d.motionCurrentIsolated||!d.centroid)return 80;
        if(!mixed(h+sub+norm+"add r4.xy, -r3.xyxx, v5.xyxx\nmov o4.xy, r4.xyxx\n"+p+f))return 81;
        if(materialNativeParity(h+p+sub+norm+term+f,0))return 82;
        if(mixed(h+p+sub+norm+"add o4.xy, v5.xyxx, r3.xyxx\n"+f))return 83;
        if(mixed(h+p+"add r3.xy, v0.xyxx, cb0[53].xyxx\n"+norm+term+f))return 84;
        if(mixed(h+p+sub+"mul r3.xy, r3.xyxx, cb0[52].xyxx\n"+term+f))return 85;
        if(mixed(h+p+sub+norm+"add o3.xy, v5.xyxx, -r3.xyxx\n"+f))return 86;
        if(mixed(h+p+sub+norm+"mov o0.xy, r3.xyxx\n"+term+f))return 87;
        if(mixed(h+p+sub+norm+term+"mov o4.x, l(0)\n"+f))return 88;
        if(mixed(h+p+sub+norm+"discard_nz r3.x\n"+term+f))return 89;
        if(mixed(h+p+sub+norm+"add o4.xy, r1.xyxx, -r3.xyxx\n"+f))return 90;
        if(mixed(h+p+sub+norm+"add r4.xy, v5.xyxx, -r3.xyxx\nmov o0.xy, r4.xyxx\nmov o4.xy, r4.xyxx\n"+f))return 91;
        if(mixed(h+p+sub+norm+"add o4.xy, v5.xyxx, -r3.yxxx\n"+f))return 92;
        if(mixed(h+p+sub+norm+term+"mov r4.x, cb0[53].x\n"+f))return 93;
        if(mixed(h+p+sub+norm+term+"loop\nbreak\nendloop\n"+f))return 94;
        if(mixed(h+p+sub+norm+f)||mixed(h+p+term+f)||mixed(h+p+f))return 95;
    }
    {
        const std::string h="ps_4_0\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_input_ps linear v5.xyz\ndcl_constantbuffer CB0[54], immediateIndexed\ndcl_temps 8\ndcl_output o0.xyzw\ndcl_output o4.xy\n";
        const std::string p="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\nmovc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\n";
        const std::string current="add r3.xy, v0.xyxx, -cb0[53].xyxx\nmul r3.xy, r3.xyxx, cb0[52].zwzz\n";
        const std::string divide="div r6.xy, v5.xyxx, v5.zzzz\n";
        const std::string reciprocal="rcp r7.x, v5.z\nmul r6.xy, v5.xyxx, r7.xxxx\n";
        const std::string uv="mad r6.xy, r6.xyxx, l(0.5, -0.5, 0, 0), l(0.5)\n";
        const std::string split="mul r6.xy, r6.xyxx, l(0.5, -0.5, 0, 0)\nadd r6.xy, r6.xyxx, l(0.5)\n";
        const std::string end="add o4.xy, r6.xyxx, -r3.xyxx\nret\n";
        auto strict=[&](const std::string& code){return materialNativeParity(code,0,&d,true,5);};
        if(!strict(h+p+current+divide+uv+end)||!d.motionPreviousUv||!d.motionCurrentIsolated)return 100;
        auto chroma=p;chroma.replace(chroma.find("movc o0.xyzw"),chroma.size()-chroma.find("movc o0.xyzw"),
            "movc o0.y, r2.x, l(1), l(0)\n");
        if(!materialNativeParity(h+chroma+current+divide+uv+end,0,&d,true,5,3,true))return 171;
        // The owner corpus has 112 first mixed-motion LOD refusals.
        // Reuse only the independent Texture2D/default sampler query.
        auto lodHeader=h;
        lodHeader.replace(0,6,"ps_4_1");
        lodHeader.insert(lodHeader.find("dcl_temps"),
            "dcl_input_ps linear v6.xy\ndcl_resource_texture2d (float,float,float,float) t3\n"
            "dcl_sampler s3, mode_default\n");
        const std::string lod="lod r7.z, v6.xyxx, t3.x, s3\n";
        const std::string lodVector="lod r7.zw, v6.xyxx, t3.xyzw, s3\n";
        const std::string lodNoSwizzle="lod r7.zw, v6.xyxx, t3, s3\n";
        const std::string lodReordered="lod r7.zw, v6.xyxx, t3.yx, s3\n";
        if(!strict(lodHeader+lodVector+p+current+divide+uv+end)||
           !strict(lodHeader+lodNoSwizzle+p+current+divide+uv+end)||
           !strict(lodHeader+lodReordered+p+current+divide+uv+end)||
           !strict(lodHeader+lod+p+current+divide+uv+end)||
           !materialNativeParity(lodHeader+lod+p+current+divide+uv+end,0,&d,true)||
           !materialNativeParity(lodHeader+lod+chroma+current+divide+uv+end,0,&d,true,5,3,true))return 173;
        if(strict(lodHeader+p+current+divide+uv+lod+end)==false)return 174;
        if(strict(lodHeader+"lod r7.z, v0.xyxx, t3.x, s3\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.z, v5.xyxx, t3.x, s3\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.z, cb0[53].xyxx, t3.x, s3\n"+p+current+divide+uv+end))return 175;
        if(strict(lodHeader+p+current+"lod r7.z, r3.xyxx, t3.x, s3\n"+divide+uv+end)||
           strict(lodHeader+p+current+divide+uv+"lod r7.z, r6.xyxx, t3.x, s3\n"+end)||
           strict(lodHeader+p+current+divide+uv+"lod r3.x, v6.xyxx, t3.x, s3\n"+end))return 176;
        if(strict(lodHeader+"lod r7.z, v6.xyxx, t2.x, s3\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.z, v6.xyxx, t3.x, s2\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.z, v6.xyxx, t3[r0.x].x, s3\n"+p+current+divide+uv+end))return 177;
        if(strict(lodHeader+"lod o0.z, v6.xyxx, t3.x, s3\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.zw, v6.xyxx, t3.xyzq, s3\n"+p+current+divide+uv+end)||
           strict(lodHeader+"lod r7.zw, v6.xyxx, t3[r0.x].xyzw, s3\n"+p+current+divide+uv+end))return 178;
        if(materialNativeParity(h+p+current+divide+uv+end,0,&d,true,5,3,true)||
           materialNativeParity(h+chroma+current+divide+uv+end,0,&d,true,32,3,true)||
           materialNativeParity(h+chroma+"mov o1.x, r2.x\n"+current+divide+uv+end,0,&d,true,5,3,true))return 172;
        if(!strict(h+p+current+reciprocal+uv+end)||!strict(h+p+current+divide+split+end))return 101;
        // Fused current normalization/subtraction is a separate
        // dependency proof, not an assertion of identical FP rounding.
        const auto sub=current.substr(0,current.find("mul "));
        const auto fusedBase=h+p+sub+divide+uv;
        const std::string fused="mad o4.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nret\n";
        if(!strict(fusedBase+fused)||!d.motionPreviousUv||!d.motionCurrentIsolated)return 179;
        if(!strict(fusedBase+"mad o4.xy, cb0[52].zwzz, -r3.xyxx, r6.xyxx\nret\n")||
           !strict(fusedBase+"mad r4.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nmov o4.xy, r4.xyxx\nret\n"))return 180;
        if(!materialNativeParity(fusedBase+fused,0,&d,true)||d.motionPreviousUv||
           !materialNativeParity(h+chroma+sub+divide+uv+fused,0,&d,true,5,3,true))return 181;
        if(strict(fusedBase+"mad o4.xy, r3.xyxx, cb0[52].zwzz, r6.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.yxxx, cb0[52].zwzz, r6.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[52].wzww, r6.xyxx\nret\n"))return 182;
        if(strict(fusedBase+"mad o4.xy, -r3.xyxx, cb1[52].zwzz, r6.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[53].zwzz, r6.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[52].zwzz, -r6.xyxx\nret\n"))return 183;
        if(strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[52].zwzz, v5.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[52].zwzz, r6.yxxx\nret\n")||
           strict(fusedBase+"mad o0.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nret\n"))return 184;
        if(strict(h+p+current+divide+uv+fused)||
           strict(h+p+divide+uv+"mad o4.xy, -v0.xyxx, cb0[52].zwzz, r6.xyxx\nret\n")||
           strict(fusedBase+"mad r4.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nmov o0.xy, r4.xyxx\nmov o4.xy, r4.xyxx\nret\n")||
           strict(fusedBase+"mad o4.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nmov o4.x, l(0)\nret\n"))return 185;
        // Preserve exact motion expressions across register allocation
        // and scalar reciprocal placement, not arbitrary arithmetic.
        for(unsigned k=0;k<4;++k){
            const char component="xyzw"[k];
            const std::string scalar(1,component),swizzle(4,component);
            const std::string rcp="rcp r7."+scalar+", v5.z\nmul r6.xy, v5.xyxx, r7."+swizzle+"\n";
            if(!strict(h+p+current+rcp+uv+end))return 186;
            if(strict(h+p+current+"rcp r7."+scalar+", v5.x\nmul r6.xy, v5.xyxx, r7."+swizzle+"\n"+uv+end))return 187;
        }
        if(!strict(h+p+current+"rcp r7.w, v5.xxxz\nmul r6.xy, v5.xyxx, r7.wwww\n"+uv+end)||
           strict(h+p+current+"rcp r7.w, v5.zxxx\nmul r6.xy, v5.xyxx, r7.wwww\n"+uv+end))return 188;
        const std::string movedCurrent=sub+"mov r4.zw, r3.xxxy\nmul r3.xy, r4.zwzz, cb0[52].zwzz\n";
        const std::string movedPrevious=divide+"mov r7.zw, r6.xxxy\nmov r6.xy, r7.zwzz\n"+uv;
        if(!strict(h+p+movedCurrent+movedPrevious+end)||
           !materialNativeParity(h+chroma+movedCurrent+movedPrevious+end,0,&d,true,5,3,true)||
           !materialNativeParity(h+p+movedCurrent+movedPrevious+end,0,&d,true))return 189;
        if(!strict(h+p+current+divide+uv+"mov r6.xy, r6.yxxx\nmov r6.xy, r6.yxxx\n"+end)||
           !strict(h+p+current+"rcp r7.w, v5.z\nmov r7.z, r7.w\nmul r6.xy, v5.xyxx, r7.zzzz\n"+uv+end))return 190;
        if(!strict(fusedBase+"mad r4.xy, -r3.xyxx, cb0[52].zwzz, r6.xyxx\nmov r7.zw, r4.xxxy\nmov o4.xy, r7.zwzz\nret\n"))return 191;
        if(strict(h+p+current+divide+uv+"mov r6.xy, -r6.xyxx\n"+end)||
           strict(h+p+current+divide+uv+"mov r6.xy, |r6.xyxx|\n"+end)||
           strict(h+p+current+divide+uv+"mov r6.xy, r6.yxxx\n"+end)||
           strict(h+p+current+divide+uv+"mov r7.xy, r6.xzxx\n"+end))return 192;
        if(strict(h+p+current+divide+uv+"mov r7.xy, r6.xyxx\nmov o0.xy, r7.xyxx\n"+end)||
           strict(h+p+current+divide+uv+"mov r7.xy, r6.xyxx\nmov r7.y, l(0)\nadd o4.xy, r7.xyxx, -r3.xyxx\nret\n")||
           strict(h+p+current+"rcp r7.yz, v5.zzzz\nmul r6.xy, v5.xyxx, r7.yyyy\n"+uv+end))return 193;
        // Vector arithmetic may use any two temporary lanes, not just XY.
        // Source swizzles and literal components are indexed by the written lanes.
        for(unsigned x=0;x<4;++x)for(unsigned y=x+1;y<4;++y){
            const std::string mask={ "xyzw"[x], "xyzw"[y] };
            std::string input(4,'x'),pair(4,"xyzw"[x]),extent(4,'z');
            input[y]='y';pair[y]="xyzw"[y];extent[y]='w';
            const std::string reg="r3."+mask,prev="r6."+mask;
            const std::string scale="l("+std::string(x==0?"0.5":"0")+", "+(x==1?"0.5":y==1?"-0.5":"0")+", "+(x==2?"0.5":y==2?"-0.5":"0")+", "+(y==3?"-0.5":"0")+")";
            const std::string subPair="add "+reg+", v0."+input+", -cb0[53]."+input+"\n";
            const std::string normPair="mul "+reg+", r3."+pair+", cb0[52]."+extent+"\n";
            const std::string divPair="div "+prev+", v5."+input+", v5.zzzz\n";
            const std::string uvPair="mad "+prev+", r6."+pair+", "+scale+", l(0.5)\n";
            const std::string outputSwizzle=mask+std::string(2,mask[0]);
            const std::string termPair="add o4.xy, r6."+outputSwizzle+", -r3."+outputSwizzle+"\nret\n";
            if(!strict(h+p+subPair+normPair+divPair+uvPair+termPair))return 194;
            if(!materialNativeParity(h+chroma+subPair+normPair+divPair+uvPair+termPair,0,&d,true,5,3,true))return 195;
            const std::string rcpPair="rcp r7.w, v5.z\nmul "+prev+", v5."+input+", r7.wwww\n";
            const std::string splitPair="mul "+prev+", r6."+pair+", "+scale+"\nadd "+prev+", r6."+pair+", l(0.5)\n";
            if(!strict(h+p+subPair+normPair+rcpPair+splitPair+termPair))return 196;
            const std::string fusedPair="mad r4."+mask+", -r3."+pair+", cb0[52]."+extent+", r6."+pair+"\nmov o4.xy, r4."+outputSwizzle+"\nret\n";
            if(!strict(h+p+subPair+divPair+uvPair+fusedPair))return 197;
            auto wrong=input;wrong[y]='x';
            if(strict(h+p+"add "+reg+", v0."+wrong+", -cb0[53]."+input+"\n"+normPair+divPair+uvPair+termPair))return 198;
            auto wrongExtent=extent;wrongExtent[y]='z';
            if(strict(h+p+subPair+"mul "+reg+", r3."+pair+", cb0[52]."+wrongExtent+"\n"+divPair+uvPair+termPair))return 199;
            if(strict(h+p+subPair+normPair+divPair+"mad "+prev+", r6."+pair+", l(0.5), l(0.5)\n"+termPair))return 200;
            if(strict(h+p+subPair+normPair+divPair+uvPair+"mov r6."+std::string(1,mask[1])+", l(0)\n"+termPair))return 201;
        }
        if(strict(h+p+current+divide+uv+"add o4.zw, r6.xyxy, -r3.xyxy\nret\n")||
           strict(h+p+current+divide+uv+"add o0.zw, r6.xyxy, -r3.xyxy\nret\n"))return 202;
        // Exact raw clip register allocation, including separate W and
        // in-place swizzles. The previous UV proof still requires X,Y,W.
        const std::string raw="mov r4.xyz, v5.xyzx\n";
        const std::string copiedDiv="div r6.xy, r4.xyxx, r4.zzzz\n";
        if(!strict(h+p+current+raw+copiedDiv+uv+end)||
           !materialNativeParity(h+chroma+current+raw+copiedDiv+uv+end,0,&d,true,5,3,true))return 203;
        if(!strict(h+p+current+"mov r4.zw, v5.xxxy\nmov r7.y, v5.z\nrcp r7.w, r7.y\nmul r6.xy, r4.zwzz, r7.wwww\n"+uv+end))return 204;
        if(!strict(h+p+current+raw+"mov r4.xyz, r4.yzxz\ndiv r6.xy, r4.zxzz, r4.yyyy\n"+uv+end))return 205;
        if(!strict(h+p+current+"mov r4.xy, v5.xyxx\ndiv r6.xy, r4.xyxx, v5.zzzz\n"+uv+end)||
           !strict(h+p+current+"mov r7.w, v5.z\ndiv r6.xy, v5.xyxx, r7.wwww\n"+uv+end))return 206;
        if(strict(h+p+current+"mov r4.xyz, -v5.xyzx\n"+copiedDiv+uv+end)||
           strict(h+p+current+"mov r4.xyzw, v5.xyzw\n"+copiedDiv+uv+end)||
           strict(h+p+current+raw+"mov r4.z, l(1)\n"+copiedDiv+uv+end))return 207;
        if(strict(h+p+current+raw+"div r6.xy, r4.yxxx, r4.zzzz\n"+uv+end)||
           strict(h+p+current+raw+"div r6.xy, r4.xyxx, r4.zxzz\n"+uv+end)||
           strict(h+p+current+raw+"rcp r7.x, r4.x\nmul r6.xy, r4.xyxx, r7.xxxx\n"+uv+end))return 208;
        if(strict(h+p+current+raw+"mov o0.x, r4.z\n"+copiedDiv+uv+end)||
           strict(h+p+current+raw+"discard_nz r4.z\n"+copiedDiv+uv+end)||
           strict(h+p+current+raw+"mov r7.xy, r4.xwxx\n"+copiedDiv+uv+end))return 209;
        if(strict(h+p+current+"add o4.xy, v5.xyxx, -r3.xyxx\nret\n"))return 102;
        if(strict(h+p+current+"div r6.xy, v5.xyxx, v5.xxxx\n"+uv+end))return 103;
        if(strict(h+p+current+"div r6.xy, v5.xyxx, v5.zyzz\n"+uv+end))return 104;
        if(strict(h+p+current+divide+"mad r6.xy, r6.xyxx, l(0.5, 0.5, 0, 0), l(0.5)\n"+end))return 105;
        if(strict(h+p+current+divide+"mad r6.xy, r6.xyxx, l(0.5, -0.5, 0, 0), l(0.0)\n"+end))return 106;
        if(strict(h+p+current+divide+uv+"mov o0.xy, r6.xyxx\n"+end))return 107;
        if(strict(h+p+current+divide+uv+"mov r6.x, l(0)\n"+end))return 108;
        if(strict(h+p+current+divide+uv+"add o4.xy, r6.yxxx, -r3.xyxx\nret\n"))return 109;
        if(strict(h+p+current+divide+uv+"discard_nz v5.z\n"+end))return 110;
        auto wrong=h;wrong.replace(wrong.find("linear v5"),9,"linear noperspective v5");
        if(strict(wrong+p+current+divide+uv+end))return 111;
        if(materialNativeParity(h+p+current+divide+uv+end,0,&d,true,4))return 112;
        if(!materialNativeParity(h+p+current+divide+uv+end,0,&d,true)||d.motionPreviousUv)return 113;
    }
    {
        const std::string h="ps_4_0\ndcl_input_ps_siv linear noperspective centroid v0.xy, position\ndcl_input_ps linear v5.xyz\ndcl_constantbuffer CB0[54], immediateIndexed\ndcl_temps 8\ndcl_output o0.xyzw\ndcl_output o4.xyzw\n";
        const std::string p="ftoi r0.xy, v0.xyxx\nand r1.xy, r0.xyxx, l(1, 1, 0, 0)\nieq r2.x, r1.x, r1.y\nmovc o0.xyzw, r2.xxxx, l(1, 1, 1, 1), l(0, 0, 0, 0)\n";
        const std::string current="add r3.xy, v0.xyxx, -cb0[53].xyxx\nmul r3.xy, r3.xyxx, cb0[52].zwzz\n";
        const std::string prior="div r6.xy, v5.xyxx, v5.zzzz\nmad r6.xy, r6.xyxx, l(0.5, -0.5, 0, 0), l(0.5)\n";
        const std::string direct="add o4.xy, r6.xyxx, -r3.xyxx\n";
        const std::string packed="add r4.xy, r6.xyxx, -r3.xyxx\n";
        const std::string zw="mov o4.zw, l(0, 0, 0.0, 1.0)\n";
        const std::string init="mov r4.zw, l(0, 0, 0.0, 1.0)\n";
        const std::string write="mov o4.xyzw, r4.xyzw\n";
        const std::string base=h+p+current+prior;
        auto strict=[&](const std::string& tail){return materialNativeParity(base+tail+"ret\n",0,&d,true,5,15);};
        if(!strict(direct+zw)||!d.motionConstantZw||!d.motionPreviousUv)return 120;
        if(!strict(zw+direct)||!strict(direct+"mov o4.z, l(0.0)\nmov o4.w, l(1.0)\n"))return 121;
        if(!strict(packed+init+write)||!strict(init+packed+write))return 122;
        if(strict(direct)||strict(zw)||strict(direct+zw+zw))return 123;
        if(strict(direct+"mov o4.zw, v5.zzzz\n"))return 124;
        if(strict(direct+"mov o4.zw, r3.xyxy\n"))return 125;
        if(strict(direct+"mov o4.zw, l(0, 0, 0.0, 2.0)\n"))return 126;
        if(strict(packed+write)||strict(packed+init+"mov r4.w, v6.x\n"+write))return 127;
        if(strict(packed+init+"mov o4.xyzw, r4.xyxy\n"))return 128;
        if(strict(packed+init+"mov o4.xyzw, -r4.xyzw\n"))return 129;
        if(strict(packed+init+write+"mov o4.y, l(0)\n"))return 130;
        if(materialNativeParity(base+direct+zw+"ret\n",0,&d,true,5,3))return 131;
        auto wrong=base;wrong.replace(wrong.find("dcl_output o4.xyzw"),18,"dcl_output o4.xy");
        if(materialNativeParity(wrong+direct+zw+"ret\n",0,&d,true,5,15))return 132;
        if(materialNativeParity(base+direct+zw+"ret\n",0,&d,true,5,7))return 133;
    }
    std::puts("material_native_parity: all fixtures passed");
    return 0;
}
