// Offline-only adapter around the SAME bounded parser used by camera_capture.cpp.
// Input: private D3DDisassemble text on stdin. Output: derived metadata only.
#include "position_dependencies.hpp"
#include <iostream>
#include <string>

namespace {
using namespace fc4native;
constexpr std::size_t limit=1024*1024;
PositionDependencies offline(std::string_view code,bool geometry=false,std::size_t* failureOffset=nullptr,bool domain=false) {
    if(failureOffset)*failureOffset=0;
    using namespace position_detail;
    if(code.empty()||code.size()>limit)return {false,0,PositionFailure::limit};
    unsigned position=32,found=0;
    auto rest=code;
    while(!rest.empty()){
        auto nl=rest.find('\n');auto line=trim(rest.substr(0,nl));
        if(nl==S::npos)rest={};else rest.remove_prefix(nl+1);
        auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
        auto space=line.find_first_of(" \t");
        if(line.substr(0,space)!="dcl_output_siv"||space==S::npos)continue;
        auto args=trim(line.substr(space+1));auto comma=args.find(',');
        if(comma==S::npos||trim(args.substr(comma+1))!="position")continue;
        Reg reg{};
        if(!parseReg(trim(args.substr(0,comma)),reg,true)||reg.kind!='o'||reg.mask!=15)
            return {false,0,PositionFailure::signature};
        position=reg.index;++found;
    }
    if(found!=1)return {false,0,PositionFailure::signature};
    auto result=analyzePositionDependencies(code,position,32,geometry,domain,failureOffset);
    result.headerClass=headerClass(code);
    return result;
}
int selfTest(){
    const std::string sample="vs_4_0\n"
        "dcl_output_siv o3.xyzw, position\n"
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "mov r0.x, v0.x\nmov r1.xyzw, cb4[r0.x + 2].xyzw\n"
        "add o3.xyzw, r1.xyzw, cb0[44].xyzw\nret\n";
    auto r=offline(sample);
    if(!r.available||r.cb0Rows!=(std::uint64_t(1)<<44)||r.headerClass!=2)return 1;
    if(offline("vs_4_0\nmov o0.xyzw, cb0[44]\nret\n").failure!=PositionFailure::signature)return 2;
    if(offline("dcl_output_siv o0.xyzw, position\n"+sample).failure!=PositionFailure::signature)return 3;
    if(offline("vs_4_0\ndcl_output_siv o0.xyz, position\nret\n").failure!=PositionFailure::signature)return 4;
    if(offline(std::string(limit+1,' ')).failure!=PositionFailure::limit)return 5;
    const std::string unsupported="vs_4_0\ndcl_output_siv o0.xyzw, position\n  unknown_opcode o0.xyzw, v0.xyzw\nret\n";
    std::size_t failureOffset=0;
    if(offline(unsupported,false,&failureOffset).failure!=PositionFailure::opcode||
       failureOffset!=unsupported.find("unknown_opcode"))return 130;
    if(!offline(sample,false,&failureOffset).available||failureOffset)return 131;
    const std::string dsClip="ds_5_0\ndcl_input_control_point_count 3\ndcl_tessellator_domain domain_tri\n"
        "dcl_input vDomain.xyz\ndcl_output_siv o0.xyzw, position\ndcl_output_siv o1.x, clip_distance\ndcl_output o2.x\n"
        "dp4 o0.x, vDomain.xyzx, cb0[44].xyzw\ndp4 o0.y, vDomain.xyzx, cb0[45].xyzw\n"
        "dp4 o0.z, vDomain.xyzx, cb0[46].xyzw\ndp4 o0.w, vDomain.xyzx, cb0[47].xyzw\n";
    const auto dsSafe=offline(dsClip+"mov o1.x, cb1[0].x\ndiv o2.x, cb0[46].x, cb0[47].x\nret\n",false,nullptr,true);
    if(!dsSafe.available||dsSafe.cb0Rows!=(15ull<<44)||dsSafe.otherOutputRows!=(3ull<<46)||!invariantDomainOutputs(dsSafe))return 132;
    const auto dsUnsafe=offline(dsClip+"mov o1.x, cb0[44].x\nmov o2.x, cb0[53].x\nret\n",false,nullptr,true);
    if(!dsUnsafe.available||invariantDomainOutputs(dsUnsafe))return 133;
    if(offline(dsClip+"mov o1.x, cb1[0].x\nret\n",false,nullptr,true).available)return 134;
    auto dsCull=dsClip;dsCull.replace(dsCull.find("clip_distance"),13,"cull_distance");
    if(offline(dsCull+"mov o1.x, cb1[0].x\nmov o2.x, l(0)\nret\n",false,nullptr,true).available)return 135;
    if(offline("vs_4_0\ndcl_output_siv o2.xyzw, position\nif_nz v0.x\nret\n").failure!=PositionFailure::opcode)return 6;
    const std::string prefix="vs_4_0\n";
    auto product=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "imul null, r0.x, cb0[8].x, l(3)\n"
        "mov r1.xyzw, cb4[r0.x + 2].xyzw\n"
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n",0);
    if(!product.available||product.cb0Rows!=((1ull<<8)|(1ull<<44)))return 7;
    if(analyzePositionDependencies(prefix+"imul r0.x, r0.x, v0.x, l(3)\nmov o0.xyzw, r0.xxxx\nret\n",0).failure!=PositionFailure::operand)return 8;
    if(analyzePositionDependencies(prefix+"imul null, r0.x, r1.x, l(3)\nmov o0.xyzw, r0.xxxx\nret\n",0).failure!=PositionFailure::uninitialized)return 9;
    if(analyzePositionDependencies(prefix+"imul null, null, v0.x, l(3)\nret\n",0).failure!=PositionFailure::operand)return 10;
    const std::string varying=prefix+
        "mov o0.xyzw, cb0[44].xyzw\n"
        "mov o5.x, cb0[48].x\nmov o5.y, cb0[49].x\nmov o5.z, cb0[51].x\n"
        "mov o1.xyzw, v0.xyzw\n";
    if(!previousMotionVaryingCandidate(analyzePositionDependencies(varying+"ret\n",0,5)))return 11;
    if(previousMotionVaryingCandidate(analyzePositionDependencies(varying+"mov o1.x, cb0[45].x\nret\n",0,5)))return 12;
    if(previousMotionVaryingCandidate(analyzePositionDependencies(varying+"mov o5.z, cb0[53].x\nret\n",0,5)))return 13;
    if(previousMotionVaryingCandidate(analyzePositionDependencies(varying+"ret\n",0)))return 14;
    if(previousMotionVaryingCandidate(analyzePositionDependencies(varying+"mov o5.z, cb0[50].x\nret\n",0,5)))return 15;
    // MOVC reads condition plus both possible values, but independently
    // in each lane. Preserve the condition's dependency as well as values.
    const std::string conditional=prefix+
        "mov r0.xyzw, cb0[53].xyzw\nmov r0.x, v0.x\n"
        "ieq r1.xyzw, r0.xyzw, v1.xyzw\n"
        "mov r2.xyzw, cb0[52].xyzw\nmov r2.x, cb0[44].x\n"
        "movc r3.xyzw, r1.xyzw, r2.xyzw, cb0[45].xyzw\n";
    auto choice=analyzePositionDependencies(conditional+
        "mov o0.xyzw, r3.xxxx\nmov o1.xyzw, r3.yyyy\nret\n",0);
    if(!choice.available||choice.cb0Rows!=((1ull<<44)|(1ull<<45))||
       choice.otherOutputRows!=((1ull<<45)|(1ull<<52)|(1ull<<53)))return 16;
    choice=analyzePositionDependencies(conditional+"mov o0.xyzw, r3.yyyy\nret\n",0);
    if(!choice.available||choice.cb0Rows!=((1ull<<45)|(1ull<<52)|(1ull<<53)))return 17;
    // Integer skinning/address computation must retain all controlling rows.
    auto address=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "umin r0.x, cb0[8].x, l(63)\n"
        "ineg r1.x, cb0[6].x\n"
        "iadd r0.x, r0.x, r1.x\n"
        "mov r2.xyzw, cb4[r0.x + 2].xyzw\n"
        "add o0.xyzw, r2.xyzw, cb0[44].xyzw\nret\n",0);
    if(!address.available||address.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 18;
    // Saturation changes values, not their dependencies.
    auto sat=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "mov_sat r1.xyzw, r0.xyzw\nmov o0.xyzw, r1.xxxx\nret\n",0);
    if(!sat.available||sat.cb0Rows!=(1ull<<44))return 19;
    if(analyzePositionDependencies(prefix+
        "movc r0.xyzw, v0.xyzw, cb0[44].xyzw, r1.xyzw\n"
        "mov o0.xyzw, r0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized)return 20;
    // Unknown flow, shifts and cross-lane dot operations are not promoted
    // to componentwise handling.
    if(position_detail::componentwiseOpcode("dp4")||
       position_detail::componentwiseOpcode("ishl")||
       position_detail::componentwiseOpcode("if_nz"))return 21;
    // Structured branch joins: both arms, control dependence, and an
    // untouched output that must not inherit an unrelated condition.
    auto branch=analyzePositionDependencies(prefix+
        "mov o1.xyzw, cb0[48].xyzw\n"
        "if_nz cb0[8].x\nmov r0.xyzw, cb0[44].xyzw\n"
        "else\nmov r0.xyzw, cb0[45].xyzw\nendif\n"
        "mov o0.xyzw, r0.xyzw\nret\n",0);
    if(!branch.available||branch.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45))||
       branch.otherOutputRows!=(1ull<<48))return 22;
    auto optional=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[44].xyzw\n"
        "if_z cb0[6].x\nmov r0.x, cb0[45].x\nendif\n"
        "mov o0.xyzw, r0.xyzw\nret\n",0);
    if(!optional.available||optional.cb0Rows!=((1ull<<6)|(1ull<<44)|(1ull<<45)))return 23;
    auto nested=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "if_nz cb0[8].x\nif_z cb0[6].x\nmov r0.x, v0.x\n"
        "else\nmov r0.x, v1.x\nendif\nelse\nmov r0.x, v2.x\nendif\n"
        "mov r1.xyzw, cb4[r0.x].xyzw\n"
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n",0);
    if(!nested.available||nested.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 24;
    auto incomplete=analyzePositionDependencies(prefix+
        "if_nz v0.x\nmov r0.x, cb0[44].x\nendif\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0);
    if(incomplete.failure!=PositionFailure::uninitialized)return 25;
    // An unconditional overwrite after a join removes obsolete control.
    auto overwrite=analyzePositionDependencies(prefix+
        "if_nz cb0[8].x\nmov r0.xyzw, cb0[44].xyzw\n"
        "else\nmov r0.xyzw, cb0[45].xyzw\nendif\n"
        "mov r0.xyzw, cb0[47].xyzw\nmov o0.xyzw, r0.xyzw\nret\n",0);
    if(!overwrite.available||overwrite.cb0Rows!=(1ull<<47))return 26;
    if(analyzePositionDependencies(prefix+"else\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies(prefix+"endif\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies(prefix+"if_nz r0.x\nendif\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(prefix+"if_nz v0.x\nelse\nelse\nendif\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies(prefix+"if_nz v0.x\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies(prefix+"loop\nendloop\nret\n",0).failure!=PositionFailure::opcode)return 27;
    // Bounded loop fixed point: dependencies can propagate only after
    // multiple back-edges. The first possible exit is always included.
    const std::string loopSm5="vs_5_0\n";
    const std::string loopPrefix=loopSm5+
        "mov r0.xyzw, cb0[44].xyzw\nmov r1.xyzw, cb0[45].xyzw\n"
        "mov r2.xyzw, cb0[46].xyzw\n";
    auto loopResult=analyzePositionDependencies(loopPrefix+
        "loop\nbreakc_nz cb0[8].x\nmov r0.xyzw, r1.xyzw\n"
        "mov r1.xyzw, r2.xyzw\nmov r2.xyzw, cb0[47].xyzw\nendloop\n"
        "mov o0.xyzw, r0.xyzw\nret\n",0);
    if(!loopResult.available||loopResult.cb0Rows!=((15ull<<44)|(1ull<<8)))return 118;
    loopResult=analyzePositionDependencies(loopPrefix+
        "loop\nmov r0.x, cb0[6].x\nbreakc_z v0.x\nendloop\n"
        "mov o0.xyzw, r0.xxxx\nmov o1.xyzw, r1.xyzw\nret\n",0);
    if(!loopResult.available||loopResult.cb0Rows!=(1ull<<6)||loopResult.otherOutputRows!=(1ull<<45))return 119;
    loopResult=analyzePositionDependencies(loopPrefix+
        "loop\nbreakc_nz v0.x\nif_nz cb0[53].x\nmov r0.x, cb0[6].x\nendif\nendloop\n"
        "mov o0.xyzw, r0.yyyy\nmov o1.xyzw, r0.xxxx\nret\n",0);
    if(!loopResult.available||loopResult.cb0Rows!=(1ull<<44)||
       loopResult.otherOutputRows!=((1ull<<44)|(1ull<<6)|(1ull<<53)))return 120;
    // A condition that only becomes camera-dependent on a later
    // iteration must taint the loop-modified result at its exit.
    loopResult=analyzePositionDependencies(loopPrefix+
        "mov r3.x, v0.x\nloop\nbreakc_nz r3.x\nmov r0.x, v1.x\n"
        "mov r3.x, cb0[53].x\nendloop\nmov o0.xyzw, r0.xxxx\nret\n",0);
    if(!loopResult.available||loopResult.cb0Rows!=((1ull<<44)|(1ull<<53)))return 121;
    if(analyzePositionDependencies(loopSm5+
        "loop\nbreakc_nz v0.x\nmov r0.x, cb0[44].x\nendloop\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(loopSm5+"loop\nbreakc_nz r0.x\nendloop\nret\n",0).failure!=PositionFailure::uninitialized)return 122;
    for(const char* bad:{"breakc_nz v0.x\n","loop\nloop\nendloop\nendloop\n",
        "loop\nif_nz v0.x\nbreakc_nz v1.x\nendif\nendloop\n",
        "loop\nbreakc_nz v0.x\nmov o0.xyzw, v0.xyzw\nendloop\n",
        "loop\nbreakc_nz v0.x\ncontinue\nendloop\n","loop\nbreak\nendloop\n",
        "loop\nret\nendloop\n","if_nz v0.x\nloop\nbreakc_nz v1.x\nendloop\nendif\n"})
        if(analyzePositionDependencies(loopSm5+bad+"mov o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::opcode)return 123;
    // Long chains must fail closed if the fixed-point budget is exceeded.
    std::string slowLoop=loopSm5;
    for(unsigned i=0;i<20;++i)slowLoop+="mov r"+std::to_string(i)+".x, v0.x\n";
    slowLoop+="loop\nbreakc_nz v0.x\n";
    for(unsigned i=0;i<19;++i)slowLoop+="mov r"+std::to_string(i)+".x, r"+std::to_string(i+1)+".x\n";
    slowLoop+="mov r19.x, cb0[44].x\nendloop\nmov o0.xyzw, r0.xxxx\nret\n";
    if(analyzePositionDependencies(slowLoop,0).failure!=PositionFailure::limit)return 124;
    // A possibly written varying cannot disappear from the dependency set.
    if(analyzePositionDependencies(prefix+
        "mov o0.xyzw, cb0[44].xyzw\n"
        "if_nz v0.x\nmov o1.x, cb0[53].x\nendif\nret\n",0).failure!=PositionFailure::incomplete)return 29;
    std::string deep=prefix;
    for(unsigned i=0;i<5;++i)deep+="if_nz v0.x\n";
    if(analyzePositionDependencies(deep,0).failure!=PositionFailure::limit)return 28;
    // SM4.1 uses the same supported instruction subset, not arbitrary new opcodes.
    auto sm41=offline("vs_4_1\ndcl_output_siv o0.xyzw, position\nmov o0.xyzw, cb0[44].xyzw\nret\n");
    if(!sm41.available||sm41.headerClass!=3||sm41.cb0Rows!=(1ull<<44))return 30;
    if(analyzePositionDependencies("vs_4_1\nloop\nendloop\nret\n",0).failure!=PositionFailure::opcode)return 31;
    // Partial write with complete post-swizzle: y reads x, w reads z.
    auto partial=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "mov r1.yw, r0.yxwz\nmov o0.xyzw, r1.yyyy\n"
        "mov o1.xyzw, r1.wwww\nret\n",0);
    if(!partial.available||partial.cb0Rows!=(1ull<<44)||partial.otherOutputRows!=(1ull<<52))return 32;
    // Unused source components need not be initialized, but used ones must be.
    auto sparse=analyzePositionDependencies(prefix+
        "mov r0.x, cb0[44].x\nmov r1.y, r0.yxwz\n"
        "mov o0.xyzw, r1.yyyy\nret\n",0);
    if(!sparse.available||sparse.cb0Rows!=(1ull<<44))return 33;
    if(analyzePositionDependencies(prefix+
        "mov r0.x, cb0[44].x\nmov r1.w, r0.yxwz\n"
        "mov o0.xyzw, r1.wwww\nret\n",0).failure!=PositionFailure::uninitialized)return 34;
    // Explicit full swizzle supports independent conversion lanes; ambiguous
    // compact swizzles and cross-lane operations remain conservative.
    auto conversions=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "ftoi r1.xyzw, r0.xyzw\nitof r2.xyzw, r1.xyzw\n"
        "mov o0.xyzw, r2.xxxx\nret\n",0);
    if(!conversions.available||conversions.cb0Rows!=(1ull<<44))return 35;
    auto compact=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "mov r1.xy, r0.xy\nmov o0.xyzw, r1.xxxx\nret\n",0);
    if(!compact.available||compact.cb0Rows!=((1ull<<44)|(1ull<<52)))return 36;
    // Aliased partial destination must read the old lanes.
    auto alias=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "mov r0.xy, r0.yxzw\nmov o0.xyzw, r0.yyyy\nret\n",0);
    if(!alias.available||alias.cb0Rows!=(1ull<<44))return 37;
    // DP2/DP3 consume the first post-swizzle components and replicate
    // their scalar result to each enabled destination lane.
    const std::string vector=prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.xyz, cb0[44].xyz\n";
    auto dot=analyzePositionDependencies(vector+
        "dp3 o0.xyzw, r0.xyzw, cb0[45].xyzw\nret\n",0);
    if(!dot.available||dot.cb0Rows!=((1ull<<44)|(1ull<<45)))return 38;
    dot=analyzePositionDependencies(vector+
        "dp2 r1.w, r0.xzyw, cb0[45].xyzw\nmov o0.xyzw, r1.wwww\nret\n",0);
    if(!dot.available||dot.cb0Rows!=((1ull<<44)|(1ull<<45)))return 39;
    dot=analyzePositionDependencies(vector+
        "dp3_sat o0.xyzw, r0.wxyz, cb0[45].xyzw\nret\n",0);
    if(!dot.available||dot.cb0Rows!=((1ull<<44)|(1ull<<45)|(1ull<<52)))return 40;
    dot=analyzePositionDependencies(prefix+
        "mov r0.xy, cb0[44].xy\n"
        "dp2 o0.xyzw, r0.xyzw, v0.xyzw\nret\n",0);
    if(!dot.available||dot.cb0Rows!=(1ull<<44))return 41;
    if(analyzePositionDependencies(prefix+
        "mov r0.xy, cb0[44].xy\n"
        "dp3 o0.xyzw, r0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized)return 42;
    dot=analyzePositionDependencies(vector+
        "dp4 o0.xyzw, r0.xyzw, cb0[45].xyzw\nret\n",0);
    if(!dot.available||dot.cb0Rows!=((1ull<<44)|(1ull<<45)|(1ull<<52)))return 43;
    // Compact dot source swizzles stay conservative.
    dot=analyzePositionDependencies(vector+
        "dp2 o0.xyzw, r0.xw, v0.xy\nret\n",0);
    if(!dot.available||dot.cb0Rows!=((1ull<<44)|(1ull<<52)))return 44;
    auto scalarMath=analyzePositionDependencies(vector+
        "sqrt r1.xyzw, r0.xyzw\n"
        "div r2.xyzw, r1.xyzw, v0.xyzw\n"
        "round_ne r3.xyzw, r2.xyzw\nround_ni r4.xyzw, r3.xyzw\n"
        "frc r5.xyzw, r4.xyzw\n"
        "mov o0.xyzw, r5.xxxx\nmov o1.xyzw, r5.wwww\nret\n",0);
    if(!scalarMath.available||scalarMath.cb0Rows!=(1ull<<44)||
       scalarMath.otherOutputRows!=(1ull<<52))return 45;
    // Both results must use the original operands, even when a destination
    // aliases a source. Each result retains its own destination mask.
    auto two=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "imul r0.y, r1.x, r0.xyzw, v0.xyzw\n"
        "mov o0.xyzw, r1.xxxx\nmov o1.xyzw, r0.yyyy\nret\n",0);
    if(!two.available||two.cb0Rows!=(1ull<<44)||two.otherOutputRows!=(1ull<<52))return 46;
    // Same register with disjoint write masks is unambiguous.
    two=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "umul r0.y, r0.x, r0.yxzw, v0.xyzw\n"
        "mov o0.xyzw, r0.yyyy\nmov o1.xyzw, r0.xxxx\nret\n",0);
    if(!two.available||two.cb0Rows!=(1ull<<44)||two.otherOutputRows!=(1ull<<52))return 47;
    // Unsigned index arithmetic must retain both operands and propagate
    // their dependency through relative non-camera constant access.
    two=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "umul null, r0.x, cb0[8].x, l(3)\n"
        "udiv r1.x, null, r0.x, cb0[6].x\n"
        "mov r2.xyzw, cb4[r1.x + 2].xyzw\n"
        "add o0.xyzw, r2.xyzw, cb0[44].xyzw\nret\n",0);
    if(!two.available||two.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 48;
    two=analyzePositionDependencies(prefix+
        "udiv null, r0.x, cb0[8].x, cb0[6].x\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0);
    if(!two.available||two.cb0Rows!=((1ull<<6)|(1ull<<8)))return 49;
    two=analyzePositionDependencies(prefix+
        "imul r0.x, null, cb0[8].x, cb0[6].x\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0);
    if(!two.available||two.cb0Rows!=((1ull<<6)|(1ull<<8)))return 50;
    two=analyzePositionDependencies(prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "sincos_sat r0.y, r1.x, r0.xyzw\n"
        "mov o0.xyzw, r1.xxxx\nmov o1.xyzw, r0.yyyy\nret\n",0);
    if(!two.available||two.cb0Rows!=(1ull<<44)||two.otherOutputRows!=(1ull<<52))return 51;
    two=analyzePositionDependencies(prefix+
        "sincos null, r0.x, cb0[44].x\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0);
    if(!two.available||two.cb0Rows!=(1ull<<44))return 52;
    if(analyzePositionDependencies(prefix+
        "udiv r0.x, r0.xy, v0.xyzw, v1.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(prefix+
        "sincos null, null, v0.x\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(prefix+
        "umul null, r0.x, v0.x\nret\n",0).failure!=PositionFailure::operand)return 53;
    if(analyzePositionDependencies(prefix+
        "mov r0.x, cb0[44].x\n"
        "sincos r1.x, r2.y, r0.xyzw\n"
        "mov o0.xyzw, r1.xxxx\nret\n",0).failure!=PositionFailure::uninitialized)return 54;
    // A dependency in a controlling branch must remain attached to both.
    two=analyzePositionDependencies(prefix+
        "if_nz cb0[8].x\n"
        "sincos r0.x, r1.x, cb0[44].x\n"
        "else\nsincos r0.x, r1.x, cb0[45].x\nendif\n"
        "mov o0.xyzw, r0.xxxx\nmov o1.xyzw, r1.xxxx\nret\n",0);
    if(!two.available||two.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45))||
       two.otherOutputRows!=two.cb0Rows)return 55;
    // A relative branch selector must carry the camera-row dependency
    // of its address into both possible results.
    auto indirect=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "mov r0.x, cb0[8].x\n"
        "if_nz cb4[r0.x + 2].y\n"
        "mov r1.xyzw, cb0[44].xyzw\n"
        "else\nmov r1.xyzw, cb0[45].xyzw\nendif\n"
        "mov o0.xyzw, r1.xyzw\nret\n",0);
    if(!indirect.available||indirect.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 56;
    indirect=analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "mov r0.x, v0.x\n"
        "if_z cb4[r0.x].x\nmov r1.xyzw, cb0[44].xyzw\n"
        "else\nmov r1.xyzw, cb0[45].xyzw\nendif\n"
        "mov o0.xyzw, r1.xyzw\nret\n",0);
    if(!indirect.available||indirect.cb0Rows!=((1ull<<44)|(1ull<<45)))return 57;
    if(analyzePositionDependencies(prefix+
        "mov r0.x, v0.x\nif_nz cb4[r0.x].x\nendif\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "if_nz cb4[r0.x].x\nendif\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(prefix+
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "mov r0.x, v0.x\nif_nz cb4[r0.x + 192].x\nendif\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(prefix+
        "mov r0.x, v0.x\nif_nz cb0[r0.x].x\nendif\nret\n",0).failure!=PositionFailure::operand)return 58;
    // Scalar shift count contributes to every written lane, whereas
    // the shifted input contributes only its corresponding source lane.
    const std::string shifted=prefix+
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n"
        "mov r1.z, cb0[8].x\n";
    for(const char* op:{"ishl","ishr","ushr"}){
        auto shift=analyzePositionDependencies(shifted+
            op+" r2.xyzw, r0.xyzw, r1.z\n"
            "mov o0.xyzw, r2.xxxx\nmov o1.xyzw, r2.yyyy\nret\n",0);
        if(!shift.available||shift.cb0Rows!=((1ull<<8)|(1ull<<44))||
           shift.otherOutputRows!=((1ull<<8)|(1ull<<52)))return 59;
    }
    auto shift=analyzePositionDependencies(shifted+
        "ishl r2.w, r0.yzwx, r1.z\n"
        "mov o0.xyzw, r2.wwww\nret\n",0);
    if(!shift.available||shift.cb0Rows!=((1ull<<8)|(1ull<<44)))return 60;
    if(analyzePositionDependencies(shifted+
        "ishr r2.x, r0.xyzw, r1.y\n"
        "mov o0.xyzw, r2.xxxx\nret\n",0).failure!=PositionFailure::uninitialized)return 61;
    shift=analyzePositionDependencies(shifted+
        "ishl r2.x, r0.xyzw, l(3)\n"
        "mov o0.xyzw, r2.xxxx\nret\n",0);
    if(!shift.available||shift.cb0Rows!=(1ull<<44))return 62;
    // Indexed temporaries are not external constant buffers: preserve
    // stored value dependencies as well as the dynamic read address.
    const std::string array=prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "mov x0[0].xyzw, cb0[44].xyzw\n"
        "mov x0[1].xyzw, cb0[45].xyzw\n";
    auto ix=analyzePositionDependencies(array+
        "mov o0.xyzw, x0[0].xyzw\nret\n",0);
    if(!ix.available||ix.cb0Rows!=(1ull<<44))return 63;
    ix=analyzePositionDependencies(array+
        "mov r0.x, cb0[8].x\n"
        "mov o0.xyzw, x0[r0.x].xyzw\nret\n",0);
    if(!ix.available||ix.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 64;
    ix=analyzePositionDependencies(array+
        "mov r0.x, cb0[8].x\n"
        "if_nz x0[r0.x].x\nmov r1.xyzw, cb0[46].xyzw\n"
        "else\nmov r1.xyzw, cb0[47].xyzw\nendif\n"
        "mov o0.xyzw, r1.xyzw\nret\n",0);
    if(!ix.available||ix.cb0Rows!=((1ull<<8)|(15ull<<44)))return 65;
    // A branch-local write is not definite on the other branch.
    if(analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "if_nz v0.x\nmov x0[0].xyzw, cb0[44].xyzw\nendif\n"
        "mov o0.xyzw, x0[0].xyzw\nret\n",0).failure!=PositionFailure::uninitialized)return 66;
    ix=analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "if_nz cb0[8].x\nmov x0[0].xyzw, cb0[44].xyzw\n"
        "else\nmov x0[0].xyzw, cb0[45].xyzw\nendif\n"
        "mov o0.xyzw, x0[0].xyzw\nret\n",0);
    if(!ix.available||ix.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 67;
    if(analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\nmov x0[0].x, cb0[44].x\n"
        "mov r0.x, v0.x\nmov o0.xyzw, x0[r0.x].xxxx\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(array+
        "mov o0.xyzw, x0[r0.x].xyzw\nret\n",0).failure!=PositionFailure::uninitialized)return 68;
    // Static arrays are separate even when the element numbers coincide.
    ix=analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[1], 4\n"
        "dcl_indexableTemp x1[1], 4\n"
        "mov x0[0].xyzw, cb0[44].xyzw\n"
        "mov x1[0].xyzw, cb0[52].xyzw\n"
        "mov o0.xyzw, x0[0].xyzw\nmov o1.xyzw, x1[0].xyzw\nret\n",0);
    if(!ix.available||ix.cb0Rows!=(1ull<<44)||ix.otherOutputRows!=(1ull<<52))return 69;
    if(analyzePositionDependencies(array+
        "mov x0[r0.x].xyzw, v1.xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(array+
        "mov o0.xyzw, x0[2].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(prefix+
        "mov o0.xyzw, x0[0].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex)return 70;
    if(analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[128], 4\n"
        "dcl_indexableTemp x1[1], 4\nret\n",0).failure!=PositionFailure::declaration||
       analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "dcl_indexableTemp x0[2], 4\nret\n",0).failure!=PositionFailure::declaration||
       analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 0\nret\n",0).failure!=PositionFailure::declaration||
       analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 5\nret\n",0).failure!=PositionFailure::declaration)return 71;
    // Unrelated lanes may be uninitialized when a complete swizzle reads
    // only initialized components of every possible element.
    ix=analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "mov x0[0].x, cb0[44].x\nmov x0[1].x, cb0[45].x\n"
        "mov r0.x, v0.x\nmov o0.xyzw, x0[r0.x].xxxx\nret\n",0);
    if(!ix.available||ix.cb0Rows!=((1ull<<44)|(1ull<<45)))return 72;
    // Narrow indexable arrays preserve declared lanes and relative
    // address dependencies; a weak update never initializes a new lane.
    const std::string narrow=prefix+
        "dcl_indexableTemp x0[2], 2\n"
        "mov x0[0].xy, cb0[44].xy\nmov x0[1].xy, cb0[45].xy\n"
        "mov r0.x, cb0[8].x\n";
    ix=analyzePositionDependencies(narrow+
        "mov o0.xyzw, x0[r0.x].xyxy\nret\n",0);
    if(!ix.available||ix.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 112;
    ix=analyzePositionDependencies(narrow+
        "mov x0[r0.x].x, cb0[46].x\n"
        "mov o0.xyzw, x0[0].yyyy\nmov o1.xyzw, x0[1].xxxx\nret\n",0);
    if(!ix.available||ix.cb0Rows!=(1ull<<44)||
       ix.otherOutputRows!=((1ull<<8)|(1ull<<45)|(1ull<<46)))return 113;
    if(analyzePositionDependencies(narrow+
        "mov x0[0].z, v0.x\nmov o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(narrow+
        "mov x0[r0.x].w, v0.x\nmov o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(narrow+
        "mov o0.xyzw, x0[0].zzzz\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(narrow+
        "if_nz x0[r0.x].z\nendif\nmov o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::operand)return 114;
    ix=analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[1], 1\nmov x0[0].x, cb0[44].x\n"
        "dcl_indexableTemp x1[1], 3\nret\n",0);
    if(ix.available)return 115; // declarations still precede instructions
    ix=analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[1], 1\ndcl_indexableTemp x1[1], 3\n"
        "mov x0[0].x, cb0[44].x\nmov x1[0].xyz, cb0[53].xyz\n"
        "mov o0.xyzw, x0[0].xxxx\nmov o1.xyzw, x1[0].zzzz\nret\n",0);
    if(!ix.available||ix.cb0Rows!=(1ull<<44)||ix.otherOutputRows!=(1ull<<53))return 116;
    if(analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 2\nmov x0[0].x, cb0[44].x\n"
        "mov r0.x, v0.x\nmov x0[r0.x].y, cb0[45].x\n"
        "mov o0.xyzw, x0[r0.x].yyyy\nret\n",0).failure!=PositionFailure::uninitialized)return 117;
    // Immediate constants never introduce a direct cb0 dependency.
    const std::string icb=prefix+
        "dcl_immediateConstantBuffer { {1, 2, 3, 4},\n"
        "  {0x3f800000, -2.0, 3e-2, 0} } // second row\n";
    auto im=analyzePositionDependencies(icb+
        "add o0.xyzw, icb[1].xyzw, cb0[44].xyzw\nret\n",0);
    if(!im.available||im.cb0Rows!=(1ull<<44))return 73;
    im=analyzePositionDependencies(icb+
        "mov r0.x, cb0[8].x\n"
        "add o0.xyzw, icb[r0.x].xyzw, cb0[44].xyzw\nret\n",0);
    if(!im.available||im.cb0Rows!=((1ull<<8)|(1ull<<44)))return 74;
    im=analyzePositionDependencies(icb+
        "mov r0.x, cb0[8].x\n"
        "if_nz icb[r0.x + 1].x\nmov r1.xyzw, cb0[44].xyzw\n"
        "else\nmov r1.xyzw, cb0[45].xyzw\nendif\n"
        "mov o0.xyzw, r1.xyzw\nret\n",0);
    if(!im.available||im.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 75;
    im=analyzePositionDependencies(prefix+
        "dcl_immediateConstantBuffer\n{\n{1, 2,\n3, 4}\n}\n"
        "mov o0.xyzw, icb[0].xyzw\nret\n",0);
    if(!im.available||im.cb0Rows)return 76;
    if(analyzePositionDependencies(icb+
        "mov o0.xyzw, icb[2].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(prefix+
        "mov o0.xyzw, icb[0].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(icb+
        "mov o0.xyzw, icb[r0.x].xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(icb+
        "mov r0.x, v0.x\nmov o0.xyzw, icb[r0.x + 2].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex)return 77;
    if(analyzePositionDependencies(icb+
        "mov icb[0].xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(icb+
        "dcl_immediateConstantBuffer {{1,2,3,4}}\nret\n",0).failure!=PositionFailure::declaration)return 78;
    for(const char* bad:{"{}","{{1,2,3}}","{{1,2,3,4,5}}",
        "{{1,2,3,4}","{{1,2,3,4},}","{{1,2,r0,4}}","{{1,2,3,4}} mov r0.x, v0.x"})
        if(analyzePositionDependencies(prefix+"dcl_immediateConstantBuffer "+bad+
            "\nmov o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::declaration)return 79;
    std::string many=prefix+"dcl_immediateConstantBuffer {";
    for(unsigned i=0;i<1025;++i){if(i)many+=",";many+="{1,2,3,4}";}
    if(analyzePositionDependencies(many+"}\nret\n",0).failure!=PositionFailure::declaration)return 80;
    // Dynamic destination weak updates preserve old values, source
    // dependencies and the index, even on a later static read.
    const std::string weak=array+
        "mov r0.x, cb0[8].x\n"
        "mov x0[r0.x].x, cb0[46].x\n";
    auto wr=analyzePositionDependencies(weak+
        "mov o0.xyzw, x0[0].xyzw\nmov o1.xyzw, x0[1].xyzw\nret\n",0);
    if(!wr.available||wr.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<46))||
       wr.otherOutputRows!=((1ull<<8)|(1ull<<45)|(1ull<<46)))return 81;
    wr=analyzePositionDependencies(weak+
        "mov o0.xyzw, x0[0].yyyy\nret\n",0);
    if(!wr.available||wr.cb0Rows!=(1ull<<44))return 82;
    wr=analyzePositionDependencies(weak+
        "mov o0.xyzw, x0[r0.x].xxxx\nret\n",0);
    if(!wr.available||wr.cb0Rows!=((1ull<<8)|(7ull<<44)))return 83;
    // Later definite static overwrite removes all obsolete dependencies.
    wr=analyzePositionDependencies(weak+
        "mov x0[0].xyzw, cb0[47].xyzw\n"
        "mov o0.xyzw, x0[0].xyzw\nret\n",0);
    if(!wr.available||wr.cb0Rows!=(1ull<<47))return 84;
    // A possible write never establishes definite initialization.
    if(analyzePositionDependencies(prefix+
        "dcl_indexableTemp x0[2], 4\n"
        "mov r0.x, v0.x\nmov x0[r0.x].xyzw, cb0[44].xyzw\n"
        "mov o0.xyzw, x0[0].xyzw\nret\n",0).failure!=PositionFailure::uninitialized)return 85;
    wr=analyzePositionDependencies(array+
        "mov r0.x, cb0[8].x\n"
        "if_nz cb0[6].x\nmov x0[r0.x].x, cb0[46].x\nendif\n"
        "mov o0.xyzw, x0[1].xxxx\nret\n",0);
    if(!wr.available||wr.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<45)|(1ull<<46)))return 86;
    wr=analyzePositionDependencies(array+
        "mov r0.x, cb0[8].x\n"
        "mov x0[r0.x].x, x0[1].x\n"
        "mov o0.xyzw, x0[0].xxxx\nret\n",0);
    if(!wr.available||wr.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<45)))return 87;
    if(analyzePositionDependencies(array+
        "mov r0.x, v0.x\nmov x0[r0.x + 2].xyzw, v1.xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(prefix+
        "mov r0.x, v0.x\nmov x0[r0.x].xyzw, v1.xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies(array+
        "mov r0.x, v0.x\nsincos x0[r0.x].x, x0[1].x, v1.x\nret\n",0).failure!=PositionFailure::operand)return 88;
    wr=analyzePositionDependencies(array+
        "mov r0.x, cb0[8].x\n"
        "umul null, x0[r0.x].x, cb0[46].x, l(3)\n"
        "mov o0.xyzw, x0[0].xxxx\nret\n",0);
    if(!wr.available||wr.cb0Rows!=((1ull<<8)|(1ull<<44)|(1ull<<46)))return 89;
    // An address depending on a patched row cannot become invisible.
    wr=analyzePositionDependencies(array+
        "mov r0.x, cb0[53].x\nmov x0[r0.x].x, v0.x\n"
        "mov o0.xyzw, cb0[44].xyzw\nmov o1.xyzw, x0[0].xxxx\nret\n",0);
    if(!wr.available||wr.cb0Rows!=(1ull<<44)||
       wr.otherOutputRows!=((1ull<<44)|(1ull<<53)))return 90;
    // SM5 unary packing operations are lane-wise. Preserve the
    // distinction between position and unrelated output dependencies.
    const std::string packed="vs_5_0\n"
        "mov r0.xyzw, cb0[52].xyzw\nmov r0.x, cb0[44].x\n";
    for(const char* op:{"bfrev","countbits","firstbit_hi","firstbit_lo",
                        "firstbit_shi","f16tof32","f32tof16"}){
        auto pack=analyzePositionDependencies(packed+op+
            " r1.yw, r0.yxwz\n"
            "mov o0.xyzw, r1.yyyy\nmov o1.xyzw, r1.wwww\nret\n",0);
        if(!pack.available||pack.cb0Rows!=(1ull<<44)||
           pack.otherOutputRows!=(1ull<<52))return 91;
    }
    // Field insertion/extraction keep every source dependency, including
    // width, offset, inserted value and old value, independent of literals.
    auto pack=analyzePositionDependencies(packed+
        "bfi r1.x, cb0[6].x, cb0[8].x, r0.x, cb0[45].x\n"
        "mov o0.xyzw, r1.xxxx\nret\n",0);
    if(!pack.available||pack.cb0Rows!=((1ull<<6)|(1ull<<8)|(3ull<<44)))return 92;
    for(const char* op:{"ibfe","ubfe"}){
        pack=analyzePositionDependencies(packed+op+
            " r1.x, cb0[6].x, cb0[8].x, r0.x\n"
            "mov o0.xyzw, r1.xxxx\nret\n",0);
        if(!pack.available||pack.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 93;
    }
    pack=analyzePositionDependencies(packed+
        "bfi r1.xyzw, l(4,4,4,4), l(8,8,8,8), r0.xyzw, cb0[45].xyzw\n"
        "mov o0.xyzw, r1.xxxx\nret\n",0);
    if(!pack.available||pack.cb0Rows!=((3ull<<44)|(1ull<<52)))return 94;
    pack=analyzePositionDependencies(packed+
        "dcl_temps 2\nret\n",0);
    if(pack.failure!=PositionFailure::declaration)return 95;
    if(analyzePositionDependencies("vs_5_0\n"
        "bfi r0.x, l(4), l(8), v0.x, r1.x\n"
        "mov o0.xyzw, r0.xxxx\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(packed+
        "bfi r1.x, l(4), l(8), r0.x\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(packed+
        "ubfe r1.x, l(4), l(8), r0.x, r0.y\nret\n",0).failure!=PositionFailure::operand)return 96;
    for(const char* profile:{"vs_4_0\n","vs_4_1\n"})
        if(analyzePositionDependencies(std::string(profile)+
            "countbits o0.xyzw, v0.xyzw\nret\n",0).failure!=PositionFailure::opcode)return 97;
    if(analyzePositionDependencies(packed+
        "countbits_sat o0.xyzw, r0.xyzw\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies(packed+
        "dadd o0.xyzw, r0.xyzw, r0.xyzw\nret\n",0).failure!=PositionFailure::opcode)return 98;
    pack=analyzePositionDependencies("vs_5_0\n"
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "ubfe r0.x, l(4), l(8), cb0[8].x\n"
        "mov r1.xyzw, cb4[r0.x].xyzw\n"
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n",0);
    if(!pack.available||pack.cb0Rows!=((1ull<<8)|(1ull<<44)))return 99;
    // Independent synthetic read-only resource fixture. Resource data
    // never removes address, coordinate, LOD or branch dependencies.
    const std::string reads="vs_5_0\n"
        "dcl_resource_raw t0\n"
        "dcl_resource_structured t1, 32\n"
        "dcl_resource_texture3d (float,float,float,float) t2\n"
        "dcl_sampler s0, mode_default\n";
    const std::string structured="ld_structured_indexable(structured_buffer, stride=32)(mixed,mixed,mixed,mixed) ";
    const std::string raw="ld_raw_indexable(raw_buffer)(mixed,mixed,mixed,mixed) ";
    const std::string tex="sample_l_indexable(texture3d)(float,float,float,float) ";
    auto resource=analyzePositionDependencies(reads+
        "mov r0.x, cb0[6].x\n"+structured+"r1.xyzw, r0.x, cb0[8].x, t1.xyzw\n"+
        raw+"r2.xyzw, r1.x, t0.xyzw\n"+
        "add o0.xyzw, r2.xyzw, cb0[44].xyzw\nret\n",0);
    if(!resource.available||resource.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 100;
    resource=analyzePositionDependencies(reads+
        "mov r0.xyz, cb0[8].xyz\n"+
        tex+"r1.xyzw, r0.xyzx, t2.xyzw, s0, cb0[53].x\n"
        "mov o0.xyzw, cb0[44].xyzw\nmov o1.xyzw, r1.xyzw\nret\n",0);
    if(!resource.available||resource.cb0Rows!=(1ull<<44)||
       resource.otherOutputRows!=((1ull<<8)|(1ull<<53)))return 101;
    resource=analyzePositionDependencies(reads+
        "if_nz cb0[6].x\n"+raw+"r0.xyzw, cb0[8].x, t0.xyzw\n"
        "else\nmov r0.xyzw, v0.xyzw\nendif\n"
        "mov o0.xyzw, r0.xyzw\nret\n",0);
    if(!resource.available||resource.cb0Rows!=((1ull<<6)|(1ull<<8)))return 102;
    if(analyzePositionDependencies(reads+raw+"o0.xyzw, r0.x, t0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(reads+raw+"o0.xyzw, v0.x, t1.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(reads+structured+"o0.xyzw, v0.x, l(0), t3.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(reads+"ld_structured_indexable(structured_buffer, stride=16)(mixed,mixed,mixed,mixed) o0.xyzw, v0.x, l(0), t1.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(reads+tex+"o0.xyzw, v0.xyzx, t2.xyzw, s1, l(0)\nret\n",0).failure!=PositionFailure::operand)return 103;
    if(analyzePositionDependencies(reads+"dcl_resource_raw t0\nret\n",0).failure!=PositionFailure::declaration||
       analyzePositionDependencies("vs_4_0\ndcl_resource_raw t0\nret\n",0).failure!=PositionFailure::declaration||
       analyzePositionDependencies(reads+raw+"o0.xyzw, v0.x, t0[r0.x].xyzw\nret\n",0).failure!=PositionFailure::operand)return 104;
    // 2D explicit-LOD samples keep UV and LOD dependencies, but never
    // require unused coordinate lanes or allow mismatched resource shapes.
    const std::string reads2=reads+"dcl_resource_texture2d (float,float,float,float) t3\n";
    const std::string tex2="sample_l_indexable(texture2d)(float,float,float,float) ";
    auto uv=analyzePositionDependencies(reads2+
        "mov r0.xy, cb0[8].xy\n"+tex2+"r1.xyzw, r0.xyzw, t3.xyzw, s0, cb0[6].x\n"+
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n",0);
    if(!uv.available||uv.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<44)))return 108;
    uv=analyzePositionDependencies(reads2+
        "mov r0.xyzw, cb0[53].xyzw\nmov r0.xy, cb0[8].xy\n"+
        tex2+"r1.xyzw, r0.xyzw, t3.xyzw, s0, l(0)\n"+
        "mov o0.xyzw, cb0[44].xyzw\nmov o1.xyzw, r1.xyzw\nret\n",0);
    if(!uv.available||uv.cb0Rows!=(1ull<<44)||uv.otherOutputRows!=(1ull<<8))return 109;
    if(analyzePositionDependencies(reads2+tex2+"o0.xyzw, v0.xyxx, t2.xyzw, s0, l(0)\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(reads2+tex2+"o0.xyzw, v0.xyxx, t3.xyzw, s1, l(0)\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(reads2+"mov r0.x, v0.x\n"+tex2+"o0.xyzw, r0.xyzw, t3.xyzw, s0, l(0)\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(reads2+tex+"o0.xyzw, v0.xyzx, t3.xyzw, s0, l(0)\nret\n",0).failure!=PositionFailure::operand)return 110;
    for(auto op:{"rcp","rsq","exp","log","round_pi","round_z"}){
        auto unary=analyzePositionDependencies(prefix+
            "mov r0.xyzw, cb0[53].xyzw\nmov r0.x, cb0[44].x\n"+op+
            " r1.xyzw, r0.xyzw\nmov o0.xyzw, r1.xxxx\nmov o1.xyzw, r1.yyyy\nret\n",0);
        if(!unary.available||unary.cb0Rows!=(1ull<<44)||unary.otherOutputRows!=(1ull<<53))return 111;
    }
    // Actual observed resource forms: legacy SM4 2D loads and SM5
    // float array dimension queries/loads. Keep camera dependencies of
    // coordinates, slice and mip, reject undeclared/mismatched resources.
    const std::string load4=prefix+"dcl_resource_texture2d (float,float,float,float) t0\n";
    auto load=analyzePositionDependencies(load4+
        "mov r0.xyw, cb0[8].xyzw\nld r1.xyzw, r0.xyzw, t0.xyzw\n"
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n",0);
    if(!load.available||load.cb0Rows!=((1ull<<8)|(1ull<<44)))return 125;
    load=analyzePositionDependencies(load4+
        "mov r0.xyzw, cb0[53].xyzw\nmov r0.xyw, cb0[39].xyzw\n"
        "ld r1.xyzw, r0.xyzw, t0.xyzw\nmov o0.xyzw, cb0[44].xyzw\n"
        "mov o1.xyzw, r1.xyzw\nret\n",0);
    if(!load.available||load.cb0Rows!=(1ull<<44)||load.otherOutputRows!=(1ull<<39))return 126;
    // Mip W must propagate; the unused Z component must not.
    load=analyzePositionDependencies(load4+
        "mov r0.xyz, cb0[8].xyz\nmov r0.z, cb0[53].x\nmov r0.w, cb0[39].x\n"
        "ld r1.xyzw, r0.xyzw, t0.xyzw\nmov o0.xyzw, r1.xyzw\nret\n",0);
    if(!load.available||load.cb0Rows!=((1ull<<8)|(1ull<<39)))return 129;
    const std::string array5="vs_5_0\ndcl_resource_texture2darray (float,float,float,float) t0\n";
    const std::string query="resinfo_indexable(texture2darray)(float,float,float,float) ";
    const std::string arrayLoad="ld_indexable(texture2darray)(float,float,float,float) ";
    load=analyzePositionDependencies(array5+
        "mov r0.x, cb0[8].x\n"+query+"r1.zw, r0.xyzw, t0.zwxy\n"+
        "mov r2.xy, r1.zwzz\nmov r2.z, cb0[6].x\nmov r2.w, cb0[39].x\n"+
        arrayLoad+"r3.xyzw, r2.xyzw, t0.xyzw\nadd o0.xyzw, r3.xyzw, cb0[44].xyzw\nret\n",0);
    if(!load.available||load.cb0Rows!=((1ull<<6)|(1ull<<8)|(1ull<<39)|(1ull<<44)))return 127;
    if(analyzePositionDependencies(load4+"ld o0.xyzw, v0.xyzw, t1.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(load4+"ld o0.xyzw, v0.xyzw, t0[r0.x].xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(load4+"mov r0.xy, v0.xy\nld o0.xyzw, r0.xyzw, t0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(array5+arrayLoad+"o0.xyzw, v0.xyzw, t1.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(array5+"mov r0.xyz, v0.xyz\n"+arrayLoad+"o0.xyzw, r0.xyzw, t0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies(array5+"ld o0.xyzw, v0.xyzw, t0.xyzw\nret\n",0).failure!=PositionFailure::operand||
       analyzePositionDependencies(load4+query+"o0.xyzw, l(0), t0.xyzw\nret\n",0).failure!=PositionFailure::opcode)return 128;
    // GS analysis is explicit, samples every emitted vertex, and keeps
    // the intersection separate from the union of dependencies.
    const std::string gs="gs_5_0\n"
        "dcl_inputprimitive triangle\ndcl_input v[3][0].xyzw\n"
        "dcl_stream m0\ndcl_outputtopology trianglestrip\n"
        "dcl_output_siv o0.xyzw, position\ndcl_output o1.x\ndcl_maxout 3\n";
    auto firstVertex=std::string("dp4 o0.x, v[0][0].xyzw, cb0[44].xyzw\n"
        "dp4 o0.y, v[0][0].xyzw, cb0[45].xyzw\n"
        "dp4 o0.z, v[0][0].xyzw, cb0[46].xyzw\n"
        "dp4 o0.w, v[0][0].xyzw, cb0[47].xyzw\n"
        "mov o1.x, cb0[8].x\nemit_stream m0\n");
    auto secondVertex=firstVertex;
    for(std::size_t pos=0;(pos=secondVertex.find("v[0]",pos))!=std::string::npos;pos+=4)
        secondVertex[pos+2]='1';
    auto geometry=offline(gs+firstVertex+secondVertex+"cut_stream m0\nret\n",true);
    if(!geometry.available||geometry.emittedVertices!=2||geometry.cb0Rows!=(15ull<<44)||
       geometry.commonEmittedRows!=(15ull<<44)||geometry.otherOutputRows!=(1ull<<8))return 105;
    geometry=offline(gs+firstVertex+"mov o0.xyzw, cb0[52].xyzw\nmov o1.x, v[1][0].x\nemit_stream m0\nret\n",true);
    if(!geometry.available||geometry.emittedVertices!=2||geometry.commonEmittedRows||
       geometry.cb0Rows!=((15ull<<44)|(1ull<<52)))return 106;
    if(offline(gs+firstVertex+"emit_stream m0\nret\n",true).failure!=PositionFailure::incomplete||
       offline(gs+firstVertex+"mov o0.xyzw, cb0[44].xyzw\nemit_stream m0\nret\n",true).failure!=PositionFailure::incomplete||
       offline(gs+firstVertex+"mov o0.xyzw, v[3][0].xyzw\nret\n",true).failure!=PositionFailure::operand||
       offline(gs+firstVertex+"mov o0.xyzw, v[r0.x][0].xyzw\nret\n",true).failure!=PositionFailure::operand||
       offline(gs+firstVertex+"emit_stream m1\nret\n",true).failure!=PositionFailure::opcode||
       offline(gs+"if_nz v[0][0].x\n"+firstVertex+"endif\nret\n",true).failure!=PositionFailure::opcode||
       offline(gs+firstVertex+firstVertex+firstVertex+firstVertex+"ret\n",true).failure!=PositionFailure::limit||
       offline(gs+firstVertex+"ret\n").failure!=PositionFailure::version)return 107;
    return 0;
}
}
int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="--self-test")return selfTest();
    const bool geometry=argc==2&&std::string_view(argv[1])=="--geometry";
    const bool domain=argc==2&&std::string_view(argv[1])=="--domain-details";
    const bool details=domain||(argc==2&&std::string_view(argv[1])=="--vertex-details");
    if(argc!=1&&!geometry&&!details)return 2;
    std::string input;char chunk[4096];
    while(std::cin.read(chunk,sizeof chunk)||std::cin.gcount()){
        const auto n=static_cast<std::size_t>(std::cin.gcount());
        if(n>limit-input.size())return 2;
        input.append(chunk,n);
    }
    if(std::cin.bad()||!std::cin.eof())return 2;
    std::size_t failureOffset=0;
    const auto r=offline(input,geometry,details?&failureOffset:nullptr,domain);
    std::cout<<"{\"available\":"<<(r.available?"true":"false")
             <<",\"failure\":"<<static_cast<unsigned>(r.failure)
             <<",\"header_class\":"<<r.headerClass<<",\"cb0_rows\":[";
    bool first=true;
    for(unsigned i=0;i<58;++i)if(r.cb0Rows&(std::uint64_t(1)<<i)){
        if(!first)std::cout<<',';first=false;std::cout<<i;
    }
    std::cout<<"]";
    if(details){
        std::cout<<",\"failure_byte_offset\":"<<failureOffset<<",\"other_output_rows\":[";
        bool firstOther=true;
        for(unsigned i=0;i<58;++i)if(r.otherOutputRows&(std::uint64_t(1)<<i)){
            if(!firstOther)std::cout<<',';firstOther=false;std::cout<<i;
        }
        std::cout<<"]";
    }
    if(domain)std::cout<<",\"other_outputs_invariant\":"<<(invariantDomainOutputs(r)?"true":"false");
    if(geometry){
        std::cout<<",\"emitted_vertices\":"<<r.emittedVertices<<",\"common_emitted_rows\":[";
        bool firstCommon=true;
        for(unsigned i=0;i<58;++i)if(r.commonEmittedRows&(std::uint64_t(1)<<i)){
            if(!firstCommon)std::cout<<',';firstCommon=false;std::cout<<i;
        }
        std::cout<<"],\"other_output_rows\":[";
        bool firstOther=true;
        for(unsigned i=0;i<58;++i)if(r.otherOutputRows&(std::uint64_t(1)<<i)){
            if(!firstOther)std::cout<<',';firstOther=false;std::cout<<i;
        }
        std::cout<<"]";
    }
    std::cout<<"}\n";
    return std::cout?0:2;
}
