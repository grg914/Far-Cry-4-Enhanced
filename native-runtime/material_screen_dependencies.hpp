#pragma once
#include "position_dependencies.hpp"
namespace fc4native {
// Static texture/sampler operands cannot alias position or a cbuffer.
inline bool materialSampleOperand(std::string_view s,char kind,unsigned limit) noexcept {
    using namespace position_detail;
    if(s.empty()||s.front()!=kind)return false;s.remove_prefix(1);
    unsigned slot{};if(!number(s,slot,limit))return false;
    if(s.empty())return true;
    if(kind!='t'||s.front()!='.')return false;s.remove_prefix(1);
    if(s.size()!=4)return false;
    for(char c:s)if(S("xyzw").find(c)==S::npos)return false;
    return true;
}
// Deliberately narrow proof for a straight-line PS. Every read of the
// reflected position register and every access to cb0[53] must occur
// together in one exact signed XY subtraction. Do not infer semantics
// from RDEF names, a coincidental add, or an arbitrary screen-space use.
inline bool materialScreenSubtraction(std::string_view code,unsigned position) noexcept {
    using namespace position_detail;
    if(position>=32||code.empty()||code.size()>1024*1024)return false;
    if(code.back()=='\0')code.remove_suffix(1);
    bool header=false,body=false,returned=false;unsigned corrections=0,lines=0;
    while(!code.empty()){
        if(++lines>8192)return false;
        const auto nl=code.find('\n');auto line=trim(code.substr(0,nl));
        if(nl==S::npos)code={};else code.remove_prefix(nl+1);
        const auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
        if(line.empty())continue;
        if(!header){if(line!="ps_5_0")return false;header=true;continue;}
        if(returned)return false;
        const auto ws=line.find_first_of(" \t");const auto op=line.substr(0,ws);
        auto args=ws==S::npos?S{}:trim(line.substr(ws+1));
        if(starts(op,"dcl_")){
            if(body)return false;
            if(op=="dcl_constantbuffer"){
                if(args.find("dynamicIndexed")!=S::npos||args.find("immediateIndexed")==S::npos)return false;
            }else if(op!="dcl_globalFlags"&&op!="dcl_globalflags"&&op!="dcl_temps"&&
                op!="dcl_output"&&!starts(op,"dcl_input_ps")&&!starts(op,"dcl_resource")&&op!="dcl_sampler")return false;
            continue;
        }
        body=true;
        if(op=="ret"){if(!args.empty())return false;returned=true;continue;}
        // Ordinary arithmetic and read-only Texture2D sampling are
        // allowed only with static resource operands and parsed sources.
        const bool sample=op=="sample"||op=="sample_indexable(texture2d)(float,float,float,float)";
        const bool sampleL=op=="sample_l"||op=="sample_l_indexable(texture2d)(float,float,float,float)";
        const unsigned count=sample?4u:sampleL?5u:
            (op=="mov"||op=="frc"||op=="rcp"||op=="sqrt"||op=="rsq"||op=="round_ne"||op=="round_ni"||op=="round_pi"||op=="round_z")?2u:
            (op=="add"||op=="mul"||op=="min"||op=="max"||op=="div"||op=="dp2"||op=="dp3"||op=="dp4")?3u:
            op=="mad"?4u:0u;
        if(!count)return false;
        std::array<S,5> parts{};unsigned n=0,depth=0;size_t start=0;
        for(size_t i=0;i<=args.size();++i){
            if(i==args.size()||(args[i]==','&&!depth)){
                if(n>=parts.size())return false;
                parts[n++]=trim(args.substr(start,i-start));start=i+1;continue;
            }
            if(args[i]=='(')++depth;
            else if(args[i]==')'){if(!depth)return false;--depth;}
        }
        if(depth||n!=count)return false;
        std::array<Reg,5> reg{};
        if(!parseReg(parts[0],reg[0],true)||(reg[0].kind!='r'&&reg[0].kind!='o'))return false;
        bool sensitive=false;
        auto pos=[&](unsigned i){return reg[i].kind=='v'&&reg[i].index==position;};
        auto offset=[&](unsigned i){return reg[i].kind=='c'&&!reg[i].slot&&reg[i].index==53;};
        for(unsigned i=1;i<n;++i){
            if((sample||sampleL)&&(i==2||i==3)){
                if(!materialSampleOperand(parts[i],i==2?'t':'s',i==2?127u:15u))return false;
                continue;
            }
            if(literal(parts[i]))continue;
            if(!parseReg(parts[i],reg[i],false)||reg[i].relative)return false;
            if(reg[i].kind!='v'&&reg[i].kind!='r'&&reg[i].kind!='c')return false;
            sensitive|=pos(i)||offset(i);
        }
        if(!sensitive)continue;
        if(op!="add"||reg[0].mask!=3||++corrections!=1)return false;
        unsigned p=pos(1)?1:pos(2)?2:0,k=p==1?2:1;
        if(!p||!offset(k)||parts[p].empty()||parts[k].empty()||
           parts[p].front()!='v'||parts[k].front()!='-'||!starts(parts[k].substr(1),"cb0[53]"))return false;
        // No absolute modifiers or unusual swizzles. Only the destination
        // X/Y lanes are written, so source lanes 0/1 must be exactly X/Y.
        if(parts[p].find('|')!=S::npos||parts[k].find('|')!=S::npos||
           reg[p].components<2||reg[k].components<2||
           reg[p].swizzle[0]!=0||reg[p].swizzle[1]!=1||
           reg[k].swizzle[0]!=0||reg[k].swizzle[1]!=1)return false;
    }
    return header&&returned&&corrections==1;
}

// Diagnostic candidate proof, independent of shader digest. Restrict raw
// screen-position reads to ftoi.xy -> and 1 -> equality of X/Y parity.
// Track temporary lanes until the equality collapses them to a stable
// pixel-grid predicate. Unknown operations/flow fail closed. This is not
// a general interpreter or proof of material/raster admission.
// Failure metadata is a line number and opcode token only, never operands.
struct NativeParityDiagnostic {
    unsigned line{};
    std::array<char,64> opcode{};
    bool centroid{},dither{},structuredLoop{},structuredBranch{},motionCurrentIsolated{},motionPreviousUv{},motionConstantZw{};
};
inline bool materialNativeParity(std::string_view code,unsigned position,NativeParityDiagnostic* diagnostic=nullptr,bool mixedMotion=false,unsigned previous=32,unsigned motionMask=3,bool proveChromaSink=false) noexcept {
    using namespace position_detail;
    if(diagnostic)*diagnostic={};
    if(position>=32||code.empty()||code.size()>1024*1024)return false;
    if(code.back()=='\0')code.remove_suffix(1);
    const bool provePrevious=previous<32;
    if(previous>32||(provePrevious&&(!mixedMotion||previous==position)))return false;
    if((motionMask!=3&&motionMask!=15)||(!mixedMotion&&motionMask!=3))return false;
    const bool proveZw=mixedMotion&&motionMask==15;
    // Combined strict selector + previous/current motion proof remains
    // offline-only; never allow the incomplete previous-term variant.
    if(proveChromaSink&&mixedMotion&&!provePrevious)return false;
    // Stricter offline-only proof: exactly one parity equality, consumed
    // only as the selector of the sole SV_Target0.y write. It is not a
    // proof of the selected chroma values, resource layout or live OM.
    constexpr unsigned char parityPredicate=22;
    unsigned chromaWrites=0,selectorUses=0,noiseDiscards=0;
    bool previousDecl=false,previousUv=false,motionDecl=false;
    unsigned motionWritten=0;
    // Only exact literal zero/one MOVs establish a constant lane fact.
    // Any subsequent write kills it; never inferred from untracked data.
    std::array<unsigned char,256> constantLanes{};
    // 1/2 integer X/Y, 3/4 parity X/Y. Zero is untracked; in the
    // stricter offline mode retain the equality predicate as tag 22.
    // No indirect registers.
    std::array<std::array<unsigned char,4>,256> tags{};
    bool header=false,body=false,returned=false,positionDecl=false;
    unsigned lines=0,conversions=0,equalities=0,noiseSamples=0;
    bool centroid=false,structuredLoop=false,structuredBranch=false;
    // A single independent conditional region before any screen-derived
    // evidence. Both arms carry empty tags; no widening at the join.
    bool branchOpen=false,branchElse=false,branchBreak=false;
    unsigned motionSubtracts=0,motionNormalizes=0,motionTerms=0,motionWrites=0;
    // Mixed mode is separately selected by offline reflection. Tags 9/10
    // are compensated current pixel XY, 11/12 normalized XY, 13/14
    // the candidate previous-minus-current result (previous term unproven).
    // Exact loop invariant, not a widened union of conflicting tags.
    // A tag denotes an exact coordinate expression, so neither an
    // arbitrary replacement nor an unknown value can inherit that tag.
    decltype(tags) loopEntry{};
    bool inLoop=false,exitSeen=false,unconditionalExit=false;
    unsigned exitConversions=0,exitEqualities=0;
    std::array<bool,128> texture2d{};
    std::array<bool,16> normalSampler{};
    const auto plain=[](S s)noexcept{return !s.empty()&&s.front()!='-'&&s.find('|')==S::npos;};
    // Scalar literals broadcast; four-component immediates use the
    // actual destination lane (DXBC write masks need not be XY).
    const auto literalLanes=[](S s,std::array<S,4>& values)noexcept{
        if(!starts(s,"l(")||s.back()!=')')return false;
        s.remove_prefix(2);s.remove_suffix(1);unsigned n=0;
        while(!s.empty()){
            auto comma=s.find(',');auto x=trim(s.substr(0,comma));
            if(n>=4||x.empty())return false;
            values[n++]=x;
            if(comma==S::npos){s={};break;}s.remove_prefix(comma+1);
            if(s.empty())return false;
        }
        if(n==1)values.fill(values[0]);
        return n==1||n==4;
    };
    const auto lane=[](const Reg& q,unsigned k)noexcept{
        return q.components==1?q.swizzle[0]:k<q.components?q.swizzle[k]:4u;
    };
    const auto isOne=[](S x)noexcept{return x=="1"||x=="0x00000001"||x=="0x1";};
    // Integer immediates only. OR/XOR with an even uint32 preserves
    // the source low bit, but no other bits are proved by this tag.
    const auto evenImmediate=[](S x)noexcept{
        unsigned base=10;
        if(starts(x,"0x")){base=16;x.remove_prefix(2);}
        if(x.empty()||x.size()>(base==16?8u:10u))return false;
        uint64_t value=0;
        for(char ch:x){
            unsigned d=ch>='0'&&ch<='9'?unsigned(ch-'0'):
                ch>='a'&&ch<='f'?unsigned(ch-'a'+10):16u;
            if(d>=base)return false;
            value=value*base+d;
            if(value>0xffffffffu)return false;
        }
        return !(value&1u);
    };
    while(!code.empty()){
        if(++lines>8192)return false;
        auto nl=code.find('\n');auto line=trim(code.substr(0,nl));
        if(nl==S::npos)code={};else code.remove_prefix(nl+1);
        auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
        if(line.empty())continue;
        const auto ws=line.find_first_of(" \t");const auto op=line.substr(0,ws);
        if(diagnostic){
            diagnostic->line=lines;diagnostic->opcode={};
            // Restrict to opcode spelling, with no arbitrary token text.
            const auto token=op.substr(0,op.find('('));
            if(!token.empty()&&token.size()<diagnostic->opcode.size()){
                bool valid=true;
                for(char ch:token)valid&=(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_';
                if(valid)for(size_t i=0;i<token.size();++i)diagnostic->opcode[i]=token[i];
            }
        }
        if(!header){
            if(line!="ps_4_0"&&line!="ps_4_1"&&line!="ps_5_0")return false;
            header=true;continue;
        }
        if(returned)return false;
        auto args=ws==S::npos?S{}:trim(line.substr(ws+1));
        if(starts(op,"dcl_")){
            if(body)return false;
            if(op=="dcl_input_ps_siv"&&args.find(", position")!=S::npos){
                constexpr S prefix="linear noperspective ";
                if(positionDecl||!starts(args,prefix))return false;
                auto operand=args.substr(prefix.size());
                constexpr S centroidPrefix="centroid ";
                if(starts(operand,centroidPrefix)){centroid=true;operand.remove_prefix(centroidPrefix.size());}
                const auto comma=operand.find(',');
                Reg input{};
                if(comma==S::npos||trim(operand.substr(comma+1))!="position"||
                    !parseReg(trim(operand.substr(0,comma)),input,false)||input.kind!='v'||input.index!=position||
                    !(input.mask&1)||!(input.mask&2))return false;
                positionDecl=true;
            }else if(op=="dcl_constantbuffer"){
                if(args.find("dynamicIndexed")!=S::npos||args.find("immediateIndexed")==S::npos)return false;
            }else if(op!="dcl_globalFlags"&&op!="dcl_globalflags"&&op!="dcl_temps"&&op!="dcl_output"&&
                !starts(op,"dcl_input_ps")&&!starts(op,"dcl_resource")&&op!="dcl_sampler")return false;
            // Centroid interpolation is only a candidate for a later
            // single-sample OM proof; sample-frequency remains unsupported.
            // Previous clip coordinates must be perspective interpolated.
            // TEXCOORD3 and its exclusive register are checked by reflection.
            if(provePrevious&&op=="dcl_input_ps"){
                auto arg=args;
                bool linear=starts(arg,"linear ");
                if(linear){arg.remove_prefix(7);if(starts(arg,"centroid "))arg.remove_prefix(9);}
                Reg input{};
                if(parseReg(arg,input,false)&&input.kind=='v'&&input.index==previous){
                    if(!linear||previousDecl||input.mask!=7u||arg.find('|')!=S::npos)return false;
                    previousDecl=true;
                }
            }
            if(mixedMotion&&op=="dcl_output"){
                Reg out{};
                if(!parseReg(args,out,true)||out.kind!='o')return false;
                if(out.index==4){
                    if(motionDecl||out.mask!=motionMask)return false;
                    motionDecl=true;
                }
            }
            if(starts(op,"dcl_input_ps")&&args.find("sample")!=S::npos)return false;
            if(starts(op,"dcl_input_ps")&&args.find("centroid")!=S::npos)centroid=true;
            if(op=="dcl_resource_texture2d"){
                constexpr S fmt="(float,float,float,float)";
                if(starts(args,fmt)){
                    auto reg=trim(args.substr(fmt.size()));unsigned slot{};
                    if(starts(reg,"t")){reg.remove_prefix(1);if(number(reg,slot,127)&&reg.empty())texture2d[slot]=true;}
                }
            }
            if(op=="dcl_sampler"){
                auto reg=args;unsigned slot{};
                if(starts(reg,"s")){reg.remove_prefix(1);if(number(reg,slot,15)&&trim(reg)==", mode_default")normalSampler[slot]=true;}
            }
            continue;
        }
        body=true;
        if(unconditionalExit&&op!="endloop")return false;
        if(branchBreak&&op!="endif")return false;
        if(op=="if_nz"||op=="if_z"){
            // Deliberately exclude branches after any grid evidence,
            // including predicates collapsed by IEQ or a dither sample.
            if(mixedMotion||branchOpen||conversions||equalities||noiseSamples)return false;
            for(const auto& row:tags)for(auto tag:row)if(tag)return false;
            Reg q{};
            if(!parseReg(args,q,false)||q.relative||q.components!=1||!plain(args)||
               (q.kind!='r'&&q.kind!='v'&&q.kind!='c')||
               (q.kind=='v'&&q.index==position)||(q.kind=='c'&&!q.slot&&q.index==53))return false;
            branchOpen=true;branchElse=false;continue;
        }
        if(op=="else"){
            if(!branchOpen||branchElse||!args.empty())return false;
            branchElse=true;continue;
        }
        if(op=="endif"){
            if(!branchOpen||!args.empty())return false;
            branchOpen=false;branchElse=false;branchBreak=false;structuredBranch=true;continue;
        }
        if(op=="loop"){
            if(mixedMotion||inLoop||branchOpen||!args.empty())return false;
            inLoop=true;exitSeen=false;unconditionalExit=false;loopEntry=tags;
            continue;
        }
        if(op=="break"||op=="breakc_nz"||op=="breakc_z"){
            if(!inLoop||tags!=loopEntry)return false;
            if(op=="break"){
                if(!args.empty())return false;
                // Inside a conditional, only that arm exits the loop.
                // Its sibling/fallthrough remains reachable after ENDIF.
                if(branchOpen)branchBreak=true;
                else unconditionalExit=true;
            }else{
                if(branchOpen)return false;
                Reg q{};
                if(!parseReg(args,q,false)||q.relative||q.components!=1||!plain(args)||
                   (q.kind!='r'&&q.kind!='v'&&q.kind!='c')||
                   (q.kind=='v'&&q.index==position)||(q.kind=='c'&&!q.slot&&q.index==53)||
                   (q.kind=='r'&&tags[q.index][q.swizzle[0]]))return false;
            }
            // Every syntactically reachable exit must independently
            // preserve the exact state. Retain only evidence present on
            // all exits (including an early exit in the first iteration).
            if(!exitSeen||conversions<exitConversions)exitConversions=conversions;
            if(!exitSeen||equalities<exitEqualities)exitEqualities=equalities;
            exitSeen=true;continue;
        }
        if(op=="endloop"){
            if(!inLoop||branchOpen||!args.empty()||!exitSeen||tags!=loopEntry)return false;
            conversions=exitConversions;equalities=exitEqualities;
            inLoop=false;unconditionalExit=false;structuredLoop=true;continue;
        }
        if(op=="ret"){if(inLoop||branchOpen||!args.empty())return false;returned=true;continue;}
        const bool sample=op=="sample"||op=="sample_indexable(texture2d)(float,float,float,float)";
        const bool sampleL=op=="sample_l"||op=="sample_l_indexable(texture2d)(float,float,float,float)";
        if(op=="discard_nz"||op=="discard_z"){
            if(branchOpen)return false;
            Reg q{};
            if(!parseReg(args,q,false)||q.relative||(q.kind!='r'&&q.kind!='v'&&q.kind!='c')||
                (q.kind=='v'&&(q.index==position||(provePrevious&&q.index==previous)))||(q.kind=='c'&&!q.slot&&q.index==53))return false;
            if(q.kind=='r')for(unsigned k=0;k<4;++k)if((q.mask&(1u<<k))&&tags[q.index][k]){
                if(!proveChromaSink||op!="discard_nz"||inLoop||q.components!=1||!plain(args)||
                   tags[q.index][k]!=27||++noiseDiscards!=1)return false;
                // The only sink of the exact native noise threshold.
                tags[q.index][k]=28; // still tainted: never reuse after discard
            }
            continue;
        }
        // SM4.1 parallax materials query texture LOD before the native
        // grid encoder. Only an independent, declared Texture2D/default
        // sampler query is supported here. No native-grid LOD proof.
        // The same independent query is safe for the offline mixed-motion
        // proof: offset, position and (when proven) previous-clip tags
        // are rejected by the common operand and destination checks.
        const bool lod=op=="lod";
        const auto a=arity(op);
        const unsigned count=(sample||lod)?4u:sampleL?5u:a?a+1:0u;
        if(!count||count>5)return false;
        std::array<S,5> parts{};unsigned n=0,depth=0;size_t start=0;
        for(size_t i=0;i<=args.size();++i){
            if(i==args.size()||(args[i]==','&&!depth)){
                if(n>=parts.size())return false;
                parts[n++]=trim(args.substr(start,i-start));start=i+1;continue;
            }
            if(args[i]=='(')++depth;
            else if(args[i]==')'){if(!depth)return false;--depth;}
        }
        if(depth||n!=count)return false;
        std::array<Reg,5> reg{};
        if(!parseReg(parts[0],reg[0],true)||(reg[0].kind!='r'&&reg[0].kind!='o'))return false;
        auto sensitive=[&](unsigned i)noexcept{
            const auto& q=reg[i];
            if(q.kind=='v'&&(q.index==position||(provePrevious&&q.index==previous)))return true;
            if(q.kind=='r')for(unsigned k=0;k<4;++k)if((q.mask&(1u<<k))&&tags[q.index][k])return true;
            return false;
        };
        bool used=false;
        for(unsigned i=1;i<n;++i){
            if(lod&&(i==2||i==3)){
                auto operand=parts[i];unsigned slot{};
                if(i==2){
                    if(!starts(operand,"t"))return false;operand.remove_prefix(1);
                    if(!number(operand,slot,127)||!texture2d[slot])return false;
                    // DXBC LOD accepts an optional one-to-four component
                    // resource swizzle; an omitted swizzle is also valid.
                    if(!operand.empty()){
                        if(operand.front()!='.')return false;operand.remove_prefix(1);
                        if(operand.empty()||operand.size()>4)return false;
                        for(char ch:operand)if(S("xyzw").find(ch)==S::npos)return false;
                    }
                }else{
                    if(!starts(operand,"s"))return false;operand.remove_prefix(1);
                    if(!number(operand,slot,15)||!operand.empty()||!normalSampler[slot])return false;
                }
                continue;
            }
            if((sample||sampleL)&&(i==2||i==3)){
                if(!materialSampleOperand(parts[i],i==2?'t':'s',i==2?127u:15u))return false;
                continue;
            }
            if(literal(parts[i]))continue;
            if(!parseReg(parts[i],reg[i],false)||reg[i].relative||
                (reg[i].kind!='v'&&reg[i].kind!='r'&&reg[i].kind!='c'))return false;
            // Offset reads are sensitive only in the separately selected
            // mixed diagnostic; ordinary parity retains its original refusal.
            const bool offset=reg[i].kind=='c'&&!reg[i].slot&&reg[i].index==53;
            if(offset&&!mixedMotion)return false;
            used|=offset||sensitive(i);
        }
        std::array<unsigned char,4> next{};
        const auto& dst=reg[0];
        if(proveChromaSink){
            // A write before or after the proven MOVC could mask its
            // result. Refuse every other writer, including wider masks.
            if(dst.kind=='o'&&dst.index==0&&(dst.mask&2u)){
                if(inLoop||branchOpen||op!="movc"||dst.mask!=2u||++chromaWrites!=1)return false;
            }
            if(inLoop&&used)return false;
        }
        // Neither a raw position nor an intermediate tagged coordinate
        // may reach LOD. Keep it outside control flow and out of outputs.
        // No screen-sensitive operation, implicit-derivative sample or
        // LOD query within the independent conditional region.
        if(branchOpen&&(used||sample||lod))return false;
        // LOD returns a vector. Its written lanes remain untagged; this
        // proves only an independent Texture2D query, never previous UV.
        if(lod&&(used||inLoop||dst.kind!='r'||!dst.mask||
                 (reg[1].kind!='r'&&reg[1].kind!='v')||!plain(parts[1])||
                 lane(reg[1],0)>=4||lane(reg[1],1)>=4))return false;
        const auto isOffset=[&](unsigned i)noexcept{return reg[i].kind=='c'&&!reg[i].slot&&reg[i].index==53;};
        const auto isPosition=[&](unsigned i)noexcept{return reg[i].kind=='v'&&reg[i].index==position;};
        // Vector motion arithmetic may write any ordered pair of temporary lanes.
        // Outputs still require Target4.xy; packed XYZW MOV reads XY normally.
        unsigned mx=0,my=1,pairCount=0;
        if(dst.kind=='r')for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
            if(pairCount==0)mx=k;
            if(pairCount==1)my=k;
            ++pairCount;
        }
        const bool motionPair=dst.mask==3||(dst.kind=='r'&&pairCount==2);
        const auto xyTags=[&](unsigned i,unsigned first)noexcept{
            const auto& q=reg[i];
            return q.kind=='r'&&lane(q,mx)<4&&lane(q,my)<4&&
                tags[q.index][lane(q,mx)]==first&&tags[q.index][lane(q,my)]==first+1;
        };
        const auto negPlain=[&](S s)noexcept{return starts(s,"-")&&plain(s.substr(1));};
        // 15 reciprocal W, 16/17 previous NDC XY, 18/19 previous
        // UV XY, 20/21 scaled NDC before the half-texel-range bias.
        // 29/30/31: exact copies of reflected previous clip X/Y/W.
        // Track raw values across register allocation only in strict
        // previous proof; no arbitrary arithmetic or modifier can create them.
        const auto prevLane=[&](unsigned i,unsigned k)noexcept -> unsigned {
            if(!provePrevious||!plain(parts[i]))return 0;
            const auto& q=reg[i];const auto src=lane(q,k);
            if(q.kind=='v'&&q.index==previous&&src<3)return 29+src;
            if(q.kind=='r'&&src<4){
                const auto tag=tags[q.index][src];
                if(tag>=29&&tag<=31)return tag;
            }
            return 0;
        };
        const auto prevXY=[&](unsigned i)noexcept{return prevLane(i,mx)==29&&prevLane(i,my)==30;};
        const auto prevW=[&](unsigned i)noexcept{return prevLane(i,mx)==31&&prevLane(i,my)==31;};
        const auto reciprocal=[&](unsigned i)noexcept{
            const auto& q=reg[i];
            return q.kind=='r'&&plain(parts[i])&&lane(q,mx)<4&&lane(q,my)<4&&
                tags[q.index][lane(q,mx)]==15&&tags[q.index][lane(q,my)]==15;
        };
        const auto half=[](S v)noexcept{return v=="0.5"||v=="0.500000"||v=="0x3f000000";};
        const auto minusHalf=[](S v)noexcept{return v=="-0.5"||v=="-0.500000"||v=="0xbf000000";};
        const bool motionOutput=mixedMotion&&dst.kind=='o'&&dst.index==4;
        const auto fixedFloat=[](S s)noexcept{
            return s=="0"||s=="0.0"||s=="0.000000"||s=="0x00000000"||
                s=="1.0"||s=="1.000000"||s=="0x3f800000";
        };
        unsigned fixedMask=0;
        if(proveZw&&op=="mov"){
            std::array<S,4> values{};
            if(literalLanes(parts[1],values))for(unsigned k=0;k<4;++k)
                if((dst.mask&(1u<<k))&&fixedFloat(values[k]))fixedMask|=1u<<k;
        }
        bool writesMotion=false;
        unsigned writesZw=0;
        if(used){
            if(proveChromaSink&&op=="movc"&&dst.kind=='o'&&dst.index==0&&dst.mask==2u){
                const auto& q=reg[1];
                // Scalar broadcast or a swizzle selecting the predicate
                // for destination Y; forbid tags in either data operand.
                const auto src=lane(q,1);
                if(q.kind!='r'||!plain(parts[1])||src>=4||
                   tags[q.index][src]!=parityPredicate||sensitive(2)||sensitive(3)||
                   ++selectorUses!=1)return false;
                // Reject any additional raw tag in the selector operand.
                for(unsigned k=0;k<4;++k)if((q.mask&(1u<<k))&&
                    tags[q.index][k]&&tags[q.index][k]!=parityPredicate)return false;
            }else if(proveChromaSink&&dst.kind=='r'&&dst.mask==1&&
                reg[1].kind=='r'&&reg[1].components==1&&plain(parts[1])&&
                tags[reg[1].index][reg[1].swizzle[0]]>=23&&tags[reg[1].index][reg[1].swizzle[0]]<=26){
                const auto tag=tags[reg[1].index][reg[1].swizzle[0]];
                const auto noiseConstant=[&](unsigned i,unsigned component,bool negative)noexcept{
                    const auto& q=reg[i];
                    return q.kind=='c'&&q.slot==2&&q.index==0&&q.components==1&&q.swizzle[0]==component&&
                        (negative?negPlain(parts[i]):plain(parts[i]));
                };
                // Exact owner-archive dither threshold, not arbitrary
                // arithmetic on a screen-dependent sample.
                if(tag==23&&op=="mad"&&noiseConstant(2,0,false)&&noiseConstant(3,1,false))next[0]=24;
                else if(tag==24&&op=="round_ne")next[0]=25;
                else if(tag==25&&op=="add"&&noiseConstant(2,2,true))next[0]=26;
                else if(tag==26&&op=="lt"&&(parts[2]=="l(0.000000)"||parts[2]=="l(0.0)"))next[0]=27;
                else return false;
            }else if(mixedMotion&&op=="add"&&dst.kind=='r'&&motionPair&&(isOffset(1)||isOffset(2))){
                const unsigned k=isOffset(1)?1:2,p=k==1?2:1;
                if(!isPosition(p)||!plain(parts[p])||!negPlain(parts[k])||
                   lane(reg[p],mx)!=0||lane(reg[p],my)!=1||lane(reg[k],mx)!=0||lane(reg[k],my)!=1||
                   ++motionSubtracts!=1)return false;
                next[mx]=9;next[my]=10;
            }else if(mixedMotion&&op=="mul"&&dst.kind=='r'&&motionPair&&(xyTags(1,9)||xyTags(2,9))){
                const unsigned p=xyTags(1,9)?1:2,k=p==1?2:1;
                const auto& q=reg[k];
                if(!plain(parts[p])||!plain(parts[k])||q.kind!='c'||q.slot||q.index!=52||
                   lane(q,mx)!=2||lane(q,my)!=3||++motionNormalizes!=1)return false;
                next[mx]=11;next[my]=12;
            }else if(provePrevious&&op=="rcp"&&dst.kind=='r'&&dst.mask&&!(dst.mask&(dst.mask-1))){
                // RCP is component-wise. A compiler may allocate the
                // reciprocal in any one temporary lane; the source must
                // still read the reflected previous clip W (v?.z) for
                // that exact written destination lane.
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    if(prevLane(1,k)!=31)return false;
                    next[k]=15;
                }
            }else if(provePrevious&&op=="div"&&dst.kind=='r'&&motionPair&&prevXY(1)&&prevW(2)){
                next[mx]=16;next[my]=17;
            }else if(provePrevious&&op=="mul"&&dst.kind=='r'&&motionPair&&
                ((prevXY(1)&&reciprocal(2))||(prevXY(2)&&reciprocal(1)))){
                next[mx]=16;next[my]=17;
            }else if(provePrevious&&op=="mad"&&dst.kind=='r'&&motionPair&&(xyTags(1,16)||xyTags(2,16))){
                const unsigned p=xyTags(1,16)?1:2,k=p==1?2:1;
                std::array<S,4> scale{},bias{};
                if(!plain(parts[p])||!literalLanes(parts[k],scale)||!literalLanes(parts[3],bias)||
                    !half(scale[mx])||!minusHalf(scale[my])||!half(bias[mx])||!half(bias[my]))return false;
                next[mx]=18;next[my]=19;
            }else if(provePrevious&&op=="mul"&&dst.kind=='r'&&motionPair&&(xyTags(1,16)||xyTags(2,16))){
                const unsigned p=xyTags(1,16)?1:2,k=p==1?2:1;
                std::array<S,4> scale{};
                if(!plain(parts[p])||!literalLanes(parts[k],scale)||!half(scale[mx])||!minusHalf(scale[my]))return false;
                next[mx]=20;next[my]=21;
            }else if(provePrevious&&op=="add"&&dst.kind=='r'&&motionPair&&(xyTags(1,20)||xyTags(2,20))){
                const unsigned p=xyTags(1,20)?1:2,k=p==1?2:1;
                std::array<S,4> bias{};
                if(!plain(parts[p])||!literalLanes(parts[k],bias)||!half(bias[mx])||!half(bias[my]))return false;
                next[mx]=18;next[my]=19;
            }else if(mixedMotion&&op=="mad"&&motionPair&&(xyTags(1,9)||xyTags(2,9))){
                // Alternative offline expression of previous UV minus
                // compensated current pixel * reciprocal viewport.
                // MAD can round differently from separate MUL/ADD; this
                // proves the dependency/shape, not numerical equivalence.
                const unsigned p=xyTags(1,9)?1:2,k=p==1?2:1;
                const auto& q=reg[k];
                const auto& prior=reg[3];
                if(!negPlain(parts[p])||!plain(parts[k])||q.kind!='c'||q.slot||q.index!=52||
                   lane(q,mx)!=2||lane(q,my)!=3||!plain(parts[3])||isOffset(3)||
                   (provePrevious?!xyTags(3,18):sensitive(3))||
                   (prior.kind!='r'&&prior.kind!='v')||lane(prior,mx)>=4||lane(prior,my)>=4||
                   ++motionNormalizes!=1||++motionTerms!=1)return false;
                previousUv=provePrevious;
                if(motionOutput)writesMotion=true;
                else if(dst.kind=='r'){next[mx]=13;next[my]=14;}
                else return false;
            }else if(mixedMotion&&op=="add"&&motionPair&&(xyTags(1,11)||xyTags(2,11))){
                const unsigned p=xyTags(1,11)?1:2,k=p==1?2:1;
                // Only prove the current term and its destination. The
                // other operand still needs independent previous-clip proof.
                if(!negPlain(parts[p])||!plain(parts[k])||isOffset(k)||
                   (provePrevious?!xyTags(k,18):sensitive(k))||
                   (reg[k].kind!='r'&&reg[k].kind!='v')||lane(reg[k],mx)>=4||lane(reg[k],my)>=4||
                   ++motionTerms!=1)return false;
                previousUv=provePrevious;
                if(motionOutput)writesMotion=true;
                else if(dst.kind=='r'){next[mx]=13;next[my]=14;}
                else return false;
            }else if(provePrevious&&op=="mov"&&dst.kind=='r'&&reg[1].kind=='v'&&reg[1].index==previous&&plain(parts[1])){
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    const auto tag=prevLane(1,k);
                    if(!tag)return false;
                    next[k]=static_cast<unsigned char>(tag);
                }
            }else if(proveChromaSink&&op=="mov"&&dst.kind=='r'&&reg[1].kind=='r'&&plain(parts[1])&&
                [&]()noexcept{
                    for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                        const auto src=lane(reg[1],k);
                        if(src>=4)return false;
                        const auto tag=tags[reg[1].index][src];
                        if(!((tag>=1&&tag<=4)||tag==parityPredicate))return false;
                    }
                    return true;
                }()){
                // Carry exact parity dependencies across register allocation.
                // Read pre-write tags even for an in-place swizzle.
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k))
                    next[k]=tags[reg[1].index][lane(reg[1],k)];
            }else if(mixedMotion&&op=="mov"&&dst.kind=='r'&&reg[1].kind=='r'&&plain(parts[1])){
                // Exact temporary-to-temporary transport of motion
                // expressions only. Preserve each source tag according
                // to the actual write mask/swizzle, including in-place
                // permutations. No untracked lane or parity/noise tag
                // may be smuggled through this alternative.
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    const auto source=lane(reg[1],k);
                    if(source>=4)return false;
                    const auto tag=tags[reg[1].index][source];
                    if((tag<9||tag>21)&&!(provePrevious&&tag>=29&&tag<=31))return false;
                    next[k]=tag;
                }
            }else if(motionOutput&&op=="mov"&&xyTags(1,13)&&plain(parts[1])&&
                (dst.mask==3||(proveZw&&dst.mask==15))){
                if(dst.mask==15){
                    const auto& q=reg[1];
                    // The packed Z/W lanes must be separately initialized
                    // by exact literal MOVs, with no motion-tag alias.
                    for(unsigned k=2;k<4;++k){
                        const auto source=lane(q,k);
                        if(source>=4||!(constantLanes[q.index]&(1u<<source))||tags[q.index][source])return false;
                    }
                    writesZw=12;
                }
                writesMotion=true;
            }else if((op=="ftoi"||(proveChromaSink&&op=="ftou"))&&dst.kind=='r'&&reg[1].kind=='v'&&reg[1].index==position&&plain(parts[1])){
                // Scalar conversions and unsigned conversion are allowed
                // only in the stricter selector proof. Runtime admission
                // still requires the full zero-origin, single-sample grid.
                unsigned axes=0;
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    const auto src=lane(reg[1],k);if(src>1||(axes&(1u<<src)))return false;
                    axes|=1u<<src;next[k]=static_cast<unsigned char>(1+src);
                }
                if(!axes||(!proveChromaSink&&axes!=3))return false;
                ++conversions;
            }else if(proveChromaSink&&(op=="or"||op=="xor")&&dst.kind=='r'){
                const unsigned t=reg[1].kind=='r'?1:2,l=t==1?2:1;
                const auto& q=reg[t];std::array<S,4> masks{};
                if(q.kind!='r'||!plain(parts[t])||!literalLanes(parts[l],masks))return false;
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    const auto src=lane(q,k);
                    if(src>=4||!evenImmediate(masks[k]))return false;
                    const auto tag=tags[q.index][src];
                    if(tag<1||tag>2)return false;
                    next[k]=tag; // only low bit, never a raw integer sink
                }
            }else if(op=="and"&&dst.kind=='r'){
                const unsigned t=reg[1].kind=='r'?1:2,l=t==1?2:1;
                const auto& q=reg[t];std::array<S,4> masks{};
                if(q.kind!='r'||!plain(parts[t])||!literalLanes(parts[l],masks))return false;
                unsigned axes=0;
                for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k)){
                    const auto src=lane(q,k);if(src>=4||!isOne(masks[k]))return false;
                    const auto tag=tags[q.index][src];if(tag<1||tag>2||(axes&(1u<<(tag-1))))return false;
                    axes|=1u<<(tag-1);next[k]=static_cast<unsigned char>(tag+2);
                }
                if(!axes||(!proveChromaSink&&axes!=3))return false;
            }else if(op=="ieq"&&dst.kind=='r'&&dst.mask&&!(dst.mask&(dst.mask-1))){
                const auto& x=reg[1];const auto& y=reg[2];
                if(x.kind!='r'||y.kind!='r'||!plain(parts[1])||!plain(parts[2])||
                    !x.mask||(x.mask&(x.mask-1))||!y.mask||(y.mask&(y.mask-1)))return false;
                const auto tx=tags[x.index][x.swizzle[0]],ty=tags[y.index][y.swizzle[0]];
                if(!((tx==3&&ty==4)||(tx==4&&ty==3)))return false;
                ++equalities;
                if(proveChromaSink){
                    if(equalities!=1||inLoop)return false;
                    for(unsigned k=0;k<4;++k)if(dst.mask&(1u<<k))next[k]=parityPredicate;
                }
            }else if(op=="mul"&&dst.kind=='r'&&dst.mask==3){
                // Separate native-grid dither path: position.xy *
                // viewport reciprocal.zw, then fixed tile frequency.
                // A reflection/OM proof of the actual buffer and viewport
                // is still necessary before these candidates can be used.
                const unsigned t=sensitive(1)?1:2,l=t==1?2:1;
                const auto& q=reg[t];const auto& k=reg[l];
                if(!plain(parts[t])||!plain(parts[l]))return false;
                if(q.kind=='v'&&q.index==position&&lane(q,0)==0&&lane(q,1)==1&&
                    k.kind=='c'&&!k.slot&&k.index==52&&lane(k,0)==2&&lane(k,1)==3){
                    next[0]=5;next[1]=6;
                }else if(q.kind=='r'&&lane(q,0)<4&&lane(q,1)<4&&
                    tags[q.index][lane(q,0)]==5&&tags[q.index][lane(q,1)]==6){
                    std::array<S,4> scale{};
                    if(!literalLanes(parts[l],scale)||
                       (scale[0]!="12.000000"&&scale[0]!="12.0")||
                       (scale[1]!="8.000000"&&scale[1]!="8.0"))return false;
                    next[0]=7;next[1]=8;
                }else return false;
            }else if(sample&&dst.kind=='r'&&!inLoop){
                // Native-grid implicit derivatives inside a loop are not
                // covered by this proof. Both legacy and typed Texture2D SAMPLE spellings have
                // the same coordinate proof; explicit LOD remains separate.
                const auto& q=reg[1];
                if(q.kind!='r'||!plain(parts[1])||lane(q,0)>=4||lane(q,1)>=4||
                    tags[q.index][lane(q,0)]!=7||tags[q.index][lane(q,1)]!=8)return false;
                auto t=parts[2],sam=parts[3];unsigned ti{},si{};
                t.remove_prefix(1);sam.remove_prefix(1);
                if(!number(t,ti,127)||!number(sam,si,15)||!texture2d[ti]||!normalSampler[si])return false;
                ++noiseSamples;
                if(proveChromaSink){
                    if(noiseSamples!=1||dst.mask!=15||(parts[2].size()<5||parts[2].substr(parts[2].size()-5)!=".xyzw"))return false;
                    next[0]=23;next[1]=next[2]=next[3]=28;
                }
            }else return false;
        }
        if(motionOutput){
            if(proveZw&&!used&&op=="mov"&&!(dst.mask&3u)&&fixedMask==dst.mask)writesZw=dst.mask;
            const unsigned proven=(writesMotion?3u:0u)|writesZw;
            if(!proven||proven!=dst.mask||(proven&~motionMask)||(motionWritten&proven))return false;
            motionWritten|=proven;
            if(writesMotion&&++motionWrites!=1)return false;
        }
        if(reg[0].kind=='r'){
            if(proveZw)constantLanes[dst.index]=static_cast<unsigned char>((constantLanes[dst.index]&~dst.mask)|fixedMask);
            for(unsigned k=0;k<4;++k)if(reg[0].mask&(1u<<k))tags[reg[0].index][k]=next[k];
        }
    }
    const bool complete=header&&positionDecl&&returned&&!inLoop&&!branchOpen&&conversions&&equalities&&
        (!mixedMotion||(motionDecl&&motionWritten==motionMask&&motionSubtracts==1&&motionNormalizes==1&&motionTerms==1&&motionWrites==1))&&
        (!provePrevious||(previousDecl&&previousUv))&&
        (!proveChromaSink||(equalities==1&&chromaWrites==1&&selectorUses==1&&noiseSamples==noiseDiscards));
    if(complete&&diagnostic){*diagnostic={};diagnostic->centroid=centroid;diagnostic->dither=noiseSamples!=0;diagnostic->structuredLoop=structuredLoop;diagnostic->structuredBranch=structuredBranch;diagnostic->motionCurrentIsolated=mixedMotion;diagnostic->motionPreviousUv=previousUv;diagnostic->motionConstantZw=proveZw;}
    return complete;
}
}
