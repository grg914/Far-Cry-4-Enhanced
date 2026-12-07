#pragma once
// Bounded conservative dependency analysis of D3DDisassemble VS 4.0/4.1/5.0 text.
// Explicit offline GS mode analyzes single-stream, statically indexed emissions.
// Explicit DS mode covers triangle domain-location, static control points
// and ordinary static patch constants. System patch inputs and dynamic indexing refuse.
// Not a general DXBC interpreter. Unknown syntax/control flow refuses the
// whole analysis. Bounded structured IF/ELSE/ENDIF is joined
// conservatively; a bounded top-level VS/DS loop with conditional exits
// uses a conservative fixed point. Nested loops, GS loop emissions and
// early returns remain unsupported.
// No shader text or bytecode is retained in the registry.
#include <array>
#include <cstdint>
#include <string_view>
#include <memory>
#include <new>
namespace fc4native {
// Fixed metadata only; never export shader text, operands or bytecode.
enum class PositionFailure : unsigned {
    none=0,notAnalyzed=1,signature=2,disassembly=3,limit=4,version=5,
    declaration=6,dynamicIndex=7,opcode=8,operand=9,uninitialized=10,incomplete=11
};
struct PositionDependencies {
    bool available{};
    std::uint64_t cb0Rows{};
    PositionFailure failure{PositionFailure::notAnalyzed};
    unsigned reflectedMajor{},reflectedMinor{},headerClass{}; // 0 unavailable, 1 VS5.0, 2 VS4.0, 3 VS4.1, 4 other
    std::uint64_t otherOutputRows{},previousVaryingRows{};
    unsigned previousVaryingMask{};
    std::uint64_t commonEmittedRows{}; // intersection of per-emission dependency unions
    unsigned emittedVertices{};
    std::uint64_t commonPreviousEmittedRows{};
};
namespace position_detail {
using S=std::string_view;
inline S trim(S s) noexcept {
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'||s.front()=='\r'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r'))s.remove_suffix(1);
    return s;
}
inline unsigned headerClass(S text) noexcept {
    while(!text.empty()){
        auto nl=text.find('\n');auto line=trim(text.substr(0,nl));
        if(nl==S::npos)text={};else text.remove_prefix(nl+1);
        auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
        if(line.empty())continue;
        return line=="vs_5_0"?1u:line=="vs_4_0"?2u:line=="vs_4_1"?3u:4u;
    }
    return 0;
}
inline bool starts(S s,S p) noexcept{return s.substr(0,p.size())==p;}
inline bool number(S& s,unsigned& n,unsigned max) noexcept {
    n=0;unsigned count=0;
    while(!s.empty()&&s.front()>='0'&&s.front()<='9'){
        if(++count>5)return false;
        n=n*10+unsigned(s.front()-'0');s.remove_prefix(1);
        if(n>max)return false;
    }
    return count!=0;
}
struct Reg {
    char kind{};unsigned index{},mask{},slot{};
    bool relative{};unsigned addressReg{},addressLane{};
    // Keep explicit source swizzle order, not just its set of lanes.
    std::array<unsigned,4> swizzle{0,1,2,3};unsigned components{4};
};
inline bool parseReg(S s,Reg& r,bool dest,bool geometry=false,bool domain=false) noexcept {
    s=trim(s);
    if(!dest&&!s.empty()&&s.front()=='-')s.remove_prefix(1);
    if(!dest&&s.size()>2&&s.front()=='|'&&s.back()=='|'){s.remove_prefix(1);s.remove_suffix(1);}
    if(s.empty())return false;
    if(starts(s,"cb")||starts(s,"CB")||starts(s,"x")||starts(s,"icb")){
        const bool indexedTemp=starts(s,"x"),immediate=starts(s,"icb");
        if(dest&&!indexedTemp)return false;
        s.remove_prefix(immediate?3:indexedTemp?1:2);
        r.kind=immediate?'i':indexedTemp?'x':'c';
        if(!immediate&&!number(s,r.slot,indexedTemp?15:13))return false;
        if(s.empty()||s.front()!='[')return false;
        s.remove_prefix(1);
        const auto close=s.find(']');
        if(close==S::npos)return false;
        auto sub=trim(s.substr(0,close));s.remove_prefix(close+1);
        if(starts(sub,"r")){
            // D3DDisassemble's ordinary relative constant-buffer operand:
            // cbN[rM.component] or cbN[rM.component + immediate].
            // No relative addressing of cb0, no computed slot, no nested
            // indexing, negative offset or unsupported address expression.
            if((dest&&!indexedTemp)||(!indexedTemp&&!immediate&&!r.slot))return false;
            sub.remove_prefix(1);
            if(!number(sub,r.addressReg,255)||sub.size()<2||sub.front()!='.')return false;
            sub.remove_prefix(1);
            auto lane=S("xyzw").find(sub.front());
            if(lane==S::npos)return false;
            r.addressLane=static_cast<unsigned>(lane);sub=trim(sub.substr(1));
            if(!sub.empty()){
                if(sub.front()!='+')return false;
                sub=trim(sub.substr(1));
                if(!number(sub,r.index,4095)||!trim(sub).empty())return false;
            }
            r.relative=true;
        }else if(!number(sub,r.index,4095)||!sub.empty())return false;
    }else if(domain&&!dest&&starts(s,"vDomain")){
        r.kind='d';s.remove_prefix(7);
    }else if(domain&&!dest&&starts(s,"vpc")){
        // Accept either static assembly spelling, vpcN or vpc[N].
        // Neither permits relative indices or implicit system factors.
        r.kind='k';s.remove_prefix(3);
        const bool bracket=starts(s,"[");
        if(bracket)s.remove_prefix(1);
        if(!number(s,r.index,31))return false;
        if(bracket){
            if(!starts(s,"]"))return false;
            s.remove_prefix(1);
        }
    }else if(domain&&!dest&&(starts(s,"vcp[")||starts(s,"vicp["))){
        // DS input control point: [point][register]. In declarations the
        // first index is the declared extent, not an individual point.
        r.kind='p';s.remove_prefix(starts(s,"vicp[")?5:4);
        if(!number(s,r.slot,32)||!starts(s,"]["))return false;
        s.remove_prefix(2);
        if(!number(s,r.index,31)||!starts(s,"]"))return false;
        s.remove_prefix(1);
    }else if(geometry&&!dest&&starts(s,"v[")){
        // GS input: v[vertex][register]. In declarations the first index
        // is the primitive's vertex count, not an individual vertex.
        r.kind='g';s.remove_prefix(2);
        if(!number(s,r.slot,6)||!starts(s,"]["))return false;
        s.remove_prefix(2);
        if(!number(s,r.index,31)||!starts(s,"]"))return false;
        s.remove_prefix(1);
    }else{
        r.kind=s.front();s.remove_prefix(1);
        if(r.kind!='r'&&r.kind!='o'&&(!(!dest&&!geometry&&!domain&&r.kind=='v')))return false;
        if(!number(s,r.index,r.kind=='r'?255:31))return false;
    }
    r.mask=15;
    if(!s.empty()){
        if(s.front()!='.')return false;s.remove_prefix(1);
        if(s.empty()||s.size()>4)return false;r.mask=0;
        r.components=static_cast<unsigned>(s.size());unsigned component=0;
        for(char c:s){
            const auto k=S("xyzw").find(c);
            if(k==S::npos||(dest&&(r.mask&(1u<<k))))return false;
            r.mask|=1u<<k;r.swizzle[component++]=static_cast<unsigned>(k);
        }
    }
    return true;
}
struct Lanes {std::array<std::uint64_t,4> deps{};unsigned initialized{};};
// A bounded separate namespace for declared indexable temporary arrays.
// Reuse the existing branch snapshots/joins; ordinary r# operands can
// never address these entries.
inline constexpr unsigned ordinaryTemps=256,indexableTempLimit=128;
struct RegisterState {
    std::array<Lanes,ordinaryTemps+indexableTempLimit> temp{};
    std::array<Lanes,32> output{};
};
struct BranchState {
    RegisterState entry{},thenExit{};
    std::uint64_t control{};
    bool hasElse{};
};
// A value is definite only when initialized on both possible paths.
// Written lanes already carry all active conditions.
template<std::size_t N>
inline void joinLanes(std::array<Lanes,N>& dst,const std::array<Lanes,N>& other) noexcept {
    for(std::size_t i=0;i<N;++i){
        dst[i].initialized&=other[i].initialized;
        for(unsigned lane=0;lane<4;++lane)
            dst[i].deps[lane]=(dst[i].initialized&(1u<<lane))?
                (dst[i].deps[lane]|other[i].deps[lane]):0;
    }
}
// Compare only definite lanes; weak updates of undefined lanes are
// not evidence of a value and must not determine convergence.
template<std::size_t N>
inline bool sameLanes(const std::array<Lanes,N>& a,const std::array<Lanes,N>& b) noexcept {
    for(std::size_t i=0;i<N;++i){
        if(a[i].initialized!=b[i].initialized)return false;
        for(unsigned lane=0;lane<4;++lane)
            if((a[i].initialized&(1u<<lane))&&a[i].deps[lane]!=b[i].deps[lane])return false;
    }
    return true;
}
struct LoopState {
    S body{};
    RegisterState header{},exit{};
    std::array<unsigned,ordinaryTemps+indexableTempLimit> written{};
    std::uint64_t control{},passControl{};
    unsigned passes{};
    bool active{},exitSeen{},passBreak{};
    void addControl(RegisterState& s) const noexcept {
        for(std::size_t i=0;i<written.size();++i)
            for(unsigned lane=0;lane<4;++lane)
                if((written[i]&s.temp[i].initialized)&(1u<<lane))
                    s.temp[i].deps[lane]|=control;
    }
};
inline bool literal(S s) noexcept {
    if(starts(s,"-"))s.remove_prefix(1);
    if(!starts(s,"l(")||s.size()<4||s.back()!=')')return false;
    // No embedded registers or expressions. Numeric literals do not
    // depend on the tracked constant buffer.
    s.remove_prefix(2);s.remove_suffix(1);
    for(char c:s)if(S("0123456789abcdefABCDEFxX.,+- eE#INFinfNa").find(c)==S::npos)return false;
    return !s.empty();
}
// Recognize a bounded immediate constant declaration without interpreting
// or retaining its values. The disassembler emits an outer brace group
// containing four-value rows; a declaration may span multiple lines.
// Reject all other tokens instead of skipping arbitrary shader text.
inline bool immediateRows(S line,S& remaining,unsigned& rows) noexcept {
    rows=0;
    unsigned phase=0,components=0;
    for(;;){
        line=trim(line);
        if(line.empty()){
            if(remaining.empty())return false;
            auto nl=remaining.find('\n');
            line=trim(remaining.substr(0,nl));
            if(nl==S::npos)remaining={};else remaining.remove_prefix(nl+1);
            auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
            continue;
        }
        const char c=line.front();
        if(phase==0||phase==1){
            if(c!='{')return false;
            line.remove_prefix(1);
            if(phase==1)components=0;
            ++phase;
        }else if(phase==2){
            auto end=line.find_first_of(",} \t\r");
            auto value=line.substr(0,end);
            if(value.empty()||value.size()>64||value.find_first_of("0123456789")==S::npos)return false;
            for(char ch:value)
                if(S("0123456789abcdefABCDEFxX.+-eE#INFinfNa").find(ch)==S::npos)return false;
            line.remove_prefix(value.size());
            ++components;phase=3;
        }else if(phase==3){
            if(components<4){
                if(c!=',')return false;
                line.remove_prefix(1);phase=2;
            }else{
                if(c!='}'||++rows>1024)return false;
                line.remove_prefix(1);phase=4;
            }
        }else{
            if(c==','){line.remove_prefix(1);phase=1;continue;}
            if(c!='}')return false;
            line.remove_prefix(1);
            return trim(line).empty();
        }
    }
}
// Bounded read-only resource instructions observed in animated vegetation.
// Resource operands have their own static register namespace. Reject
// dynamic resource selectors, undeclared bindings and unrecognized shapes.
enum class ReadResourceKind : unsigned {none,raw,structured,texture3d,texture2d,texture2darray};
enum class ReadResourceOp : unsigned {sampleOrBuffer,load,dimensions};
struct ReadResource {ReadResourceKind kind{};unsigned stride{};ReadResourceOp op{};};
inline unsigned sampledCoordinates(ReadResourceKind kind) noexcept {
    return kind==ReadResourceKind::texture2d?2u:kind==ReadResourceKind::texture3d?3u:0u;
}
inline bool resourceRegister(S s,char kind,unsigned limit,unsigned& slot,bool swizzle) noexcept {
    s=trim(s);
    if(s.empty()||s.front()!=kind)return false;
    s.remove_prefix(1);
    if(!number(s,slot,limit))return false;
    if(!swizzle)return s.empty();
    if(s.size()!=5||s.front()!='.')return false;
    for(char c:s.substr(1))if(S("xyzw").find(c)==S::npos)return false;
    return true;
}
inline bool consume(S& s,S prefix) noexcept {
    if(!starts(s,prefix))return false;
    s.remove_prefix(prefix.size());return true;
}
inline bool resourceInstruction(S line,ReadResource& resource,S& args) noexcept {
    constexpr S mixed="(mixed,mixed,mixed,mixed)";
    constexpr S floats="(float,float,float,float)";
    if(consume(line,"ld_raw_indexable(raw_buffer)")){
        resource.kind=ReadResourceKind::raw;
        if(!consume(line,mixed))return false;
    }else if(consume(line,"ld_structured_indexable(structured_buffer,")){
        resource.kind=ReadResourceKind::structured;
        line=trim(line);
        if(!consume(line,"stride=")||!number(line,resource.stride,2048)||!resource.stride||
           resource.stride%4||!consume(line,")")||!consume(line,mixed))return false;
    }else if(consume(line,"sample_l_indexable(texture3d)")){
        resource.kind=ReadResourceKind::texture3d;
        if(!consume(line,floats))return false;
    }else if(consume(line,"sample_l_indexable(texture2d)")){
        resource.kind=ReadResourceKind::texture2d;
        if(!consume(line,floats))return false;
    }else if(consume(line,"ld_indexable(texture2darray)")){
        resource.kind=ReadResourceKind::texture2darray;resource.op=ReadResourceOp::load;
        if(!consume(line,floats))return false;
    }else if(consume(line,"resinfo_indexable(texture2darray)")){
        resource.kind=ReadResourceKind::texture2darray;resource.op=ReadResourceOp::dimensions;
        if(!consume(line,floats))return false;
    }else if(consume(line,"ld")){
        // Legacy SM4 disassembly leaves the resource type on its declaration.
        // Only the exact Texture2D shape is supported by this spelling.
        resource.kind=ReadResourceKind::texture2d;resource.op=ReadResourceOp::load;
    }else return false;
    if(line.empty()||(line.front()!=' '&&line.front()!='\t'))return false;
    args=trim(line);return !args.empty();
}
inline S baseOpcode(S op) noexcept {
    if(op.size()>4&&op.substr(op.size()-4)=="_sat")op.remove_suffix(4);
    return op;
}
// SM5-only 32-bit packing and bit operations. Field operations keep
// conservative unions rather than narrowing width/offset dependencies.
inline bool sm5PackedUnary(S op) noexcept {
    return op=="bfrev"||op=="countbits"||op=="firstbit_hi"||
        op=="firstbit_lo"||op=="firstbit_shi"||op=="f16tof32"||op=="f32tof16";
}
inline bool sm5PackedOpcode(S op) noexcept {
    return sm5PackedUnary(op)||op=="bfi"||op=="ibfe"||op=="ubfe";
}
// These ordinary 32-bit DXBC instructions have componentwise dataflow,
// including MOVC's condition and BOTH possible values. Do not include
// dot products, scalar shifts, or multiple-destination instructions.
inline bool componentwiseOpcode(S op) noexcept {
    op=baseOpcode(op);
    return sm5PackedUnary(op)||op=="mov"||op=="add"||op=="mul"||op=="mad"||op=="min"||op=="max"||
        op=="movc"||op=="lt"||op=="ge"||op=="eq"||op=="ne"||
        op=="iadd"||op=="imad"||op=="umad"||op=="and"||op=="or"||op=="xor"||op=="not"||
        op=="ieq"||op=="ine"||op=="ilt"||op=="ige"||op=="ult"||op=="uge"||
        op=="imin"||op=="imax"||op=="umin"||op=="umax"||op=="ineg"||
        op=="ftoi"||op=="ftou"||op=="itof"||op=="utof"||
        op=="div"||op=="sqrt"||op=="frc"||op=="round_ne"||op=="round_ni"||
        op=="rcp"||op=="rsq"||op=="exp"||op=="log"||op=="round_pi"||op=="round_z";
}
inline unsigned arity(S op) noexcept {
    op=baseOpcode(op);
    if(sm5PackedUnary(op)||op=="mov"||op=="rcp"||op=="rsq"||op=="sqrt"||op=="exp"||op=="log"||op=="frc"||
       op=="round_ne"||op=="round_ni"||op=="round_pi"||op=="round_z"||op=="ftoi"||
       op=="ftou"||op=="itof"||op=="utof"||op=="not"||op=="ineg")return 1;
    if(op=="add"||op=="mul"||op=="min"||op=="max"||op=="div"||op=="dp2"||
       op=="dp3"||op=="dp4"||op=="lt"||op=="ge"||op=="eq"||op=="ne"||
       op=="iadd"||op=="and"||op=="or"||op=="xor"||op=="ishl"||op=="ushr"||op=="ishr"||
       op=="ieq"||op=="ine"||op=="ilt"||op=="ige"||op=="ult"||op=="uge"||
       op=="imin"||op=="imax"||op=="umin"||op=="umax")return 2;
    if(op=="mad"||op=="movc"||op=="imad"||op=="umad"||op=="ibfe"||op=="ubfe")return 3;
    if(op=="bfi")return 4;
    return 0;
}
}
inline PositionDependencies analyzePositionDependencies(std::string_view text,unsigned positionReg,unsigned previousReg=32,bool geometry=false,bool domain=false,std::size_t* failureOffset=nullptr) noexcept {
    using namespace position_detail;
    const auto* original=text.data();std::size_t offset=0;
    if(failureOffset)*failureOffset=0;
    auto fail=[&](PositionFailure why) noexcept {
        if(failureOffset)*failureOffset=offset;
        return PositionDependencies{false,0,why};
    };
    if(positionReg>=32|| (geometry&&domain))return fail(PositionFailure::signature);
    if(text.empty()||text.size()>1024*1024)return fail(PositionFailure::limit);
    // Shader creation/offline analysis only, never the per-draw path.
    // Avoid a large register-state allocation on the engine thread stack.
    std::unique_ptr<RegisterState> registers(new(std::nothrow) RegisterState{});
    if(!registers)return fail(PositionFailure::limit);
    auto& state=*registers;
    auto& temp=state.temp;auto& output=state.output;
    constexpr unsigned maxBranchDepth=4;
    // Lazy bounded heap snapshots only during shader analysis.
    std::unique_ptr<BranchState[]> branches;
    std::unique_ptr<LoopState> loop;
    unsigned branchDepth=0;
    bool version=false,sm5=false,started=false,returned=false;unsigned instructions=0;
    std::array<unsigned,14> relativeRows{};
    std::array<ReadResource,128> resources{};
    std::array<bool,16> samplers{};
    unsigned primitiveVertices=0,declaredInputVertices=0,maxEmitted=0,emitted=0;
    bool streamZero=false,outputTopology=false,positionDeclared=false;
    bool triangleDomain=false;unsigned domainMask=0,domainControlPoints=0;
    std::array<unsigned,32> domainOutputs{},domainInputs{},domainInputExtents{},domainPatchInputs{};
    auto domainInputValid=[&](const Reg& src) noexcept {
        return domainControlPoints&&src.slot<domainControlPoints&&
            src.slot<domainInputExtents[src.index]&&
            (domainInputs[src.index]&src.mask)==src.mask;
    };
    std::array<unsigned,32> geometryInputs{},geometryOutputs{};
    std::uint64_t emittedRows=0,commonRows=0,emittedOther=0,previousUnion=0,previousCommon=0;
    unsigned previousMask=15;
    auto geometryInputValid=[&](const Reg& src) noexcept {
        return primitiveVertices&&declaredInputVertices==primitiveVertices&&
            src.slot<primitiveVertices&&(geometryInputs[src.index]&src.mask)==src.mask;
    };
    struct TempArray {unsigned base{},rows{},mask{};};
    std::array<TempArray,16> indexable{};
    unsigned usedIndexable=0,icbRows=0;
    // Resolve a static element or conservatively join EVERY possible
    // dynamic read element, including address dependence. Initialization
    // is definite only when every candidate has initialized that lane.
    auto indexableValue=[&](const Reg& src,Lanes& value) noexcept {
        const auto& a=indexable[src.slot];
        if(!a.rows||src.index>=a.rows)return PositionFailure::dynamicIndex;
        if(!src.relative){value=temp[a.base+src.index];return PositionFailure::none;}
        const auto& address=temp[src.addressReg];
        if(!(address.initialized&(1u<<src.addressLane)))return PositionFailure::uninitialized;
        value.initialized=a.mask;
        for(unsigned i=0;i<a.rows;++i){
            const auto& element=temp[a.base+i];
            value.initialized&=element.initialized;
            for(unsigned lane=0;lane<4;++lane)value.deps[lane]|=element.deps[lane];
        }
        for(auto& lane:value.deps)lane|=address.deps[src.addressLane];
        return PositionFailure::none;
    };
    // Shared constant address dependency lookup. ICB data is immutable;
    // only its address may depend on cb0. Dynamic camera access is refused.
    auto relativeDependency=[&](const Reg& src,std::uint64_t& dependency) noexcept {
        const unsigned rows=src.kind=='i'?icbRows:(src.slot?relativeRows[src.slot]:0);
        if(!rows||src.index>=rows)return PositionFailure::dynamicIndex;
        if(src.relative){
            const auto& address=temp[src.addressReg];
            if(!(address.initialized&(1u<<src.addressLane)))
                return PositionFailure::uninitialized;
            dependency=address.deps[src.addressLane];
        }
        return PositionFailure::none;
    };
    while(!text.empty()){
        auto nl=text.find('\n');auto line=trim(text.substr(0,nl));
        if(nl==S::npos)text={};else text.remove_prefix(nl+1);
        auto comment=line.find("//");if(comment!=S::npos)line=trim(line.substr(0,comment));
        if(line.empty())continue;
        if(failureOffset)offset=static_cast<std::size_t>(line.data()-original);
        if(returned)return fail(PositionFailure::incomplete);
        if(!version){
            if(domain?line!="ds_5_0":geometry?(line!="gs_5_0"&&line!="gs_4_0"&&line!="gs_4_1"):
                (line!="vs_5_0"&&line!="vs_4_0"&&line!="vs_4_1"))return fail(PositionFailure::version);
            version=true;sm5=line=="vs_5_0"||line=="gs_5_0"||line=="ds_5_0";continue;
        }
        auto space=line.find_first_of(" \t");S op=line.substr(0,space);
        S args=space==S::npos?S{}:trim(line.substr(space+1));
        if(starts(op,"dcl_")){
            if(started)return fail(PositionFailure::declaration);
            if(domain){
                if(op=="dcl_input_control_point_count"||op=="dcl_inputControlPointCount"){
                    auto count=args;
                    if(domainControlPoints||!number(count,domainControlPoints,32)||!domainControlPoints||!count.empty())
                        return fail(PositionFailure::declaration);
                    continue;
                }
                if(op=="dcl_tessellator_domain"||op=="dcl_tessellatorDomain"){
                    if(triangleDomain||(args!="domain_tri"&&args!="tri"&&args!="triangle"))
                        return fail(PositionFailure::declaration);
                    triangleDomain=true;continue;
                }
                if(op=="dcl_input"||op=="dcl_input_siv"||op=="dcl_input_sgv"){
                    Reg reg{};
                    if(op!="dcl_input"||!parseReg(args,reg,false,false,true)||!reg.mask)
                        return fail(PositionFailure::declaration);
                    if(reg.kind=='d'){
                        if((reg.mask&~7u)||(domainMask&reg.mask))return fail(PositionFailure::declaration);
                        domainMask|=reg.mask;
                    }else if(reg.kind=='p'){
                        auto& extent=domainInputExtents[reg.index];
                        auto& mask=domainInputs[reg.index];
                        if(!reg.slot||(extent&&extent!=reg.slot)||(mask&reg.mask))
                            return fail(PositionFailure::declaration);
                        extent=reg.slot;mask|=reg.mask;
                    }else if(reg.kind=='k'){
                        auto& mask=domainPatchInputs[reg.index];
                        if(mask&reg.mask)return fail(PositionFailure::declaration);
                        mask|=reg.mask;
                    }else return fail(PositionFailure::declaration);
                    continue;
                }
                if(op=="dcl_output"||op=="dcl_output_siv"||op=="dcl_output_sgv"){
                    const auto comma=args.find(',');Reg reg{};
                    if(!parseReg(args.substr(0,comma),reg,true)||reg.kind!='o'||
                       (domainOutputs[reg.index]&reg.mask))return fail(PositionFailure::declaration);
                    if(op=="dcl_output"){
                        if(comma!=S::npos||reg.index==positionReg)return fail(PositionFailure::declaration);
                    }else if(op=="dcl_output_siv"&&comma!=S::npos&&trim(args.substr(comma+1))=="position"){
                        if(positionDeclared||reg.index!=positionReg||reg.mask!=15)return fail(PositionFailure::signature);
                        positionDeclared=true;
                    }else if(op!="dcl_output_siv"||comma==S::npos||
                        trim(args.substr(comma+1))!="clip_distance"||reg.index==positionReg)
                        return fail(PositionFailure::declaration);
                    domainOutputs[reg.index]|=reg.mask;continue;
                }
            }
            if(geometry){
                if(op=="dcl_inputprimitive"||op=="dcl_inputPrimitive"){
                    if(primitiveVertices)return fail(PositionFailure::declaration);
                    primitiveVertices=args=="point"?1u:args=="line"?2u:args=="triangle"?3u:
                        (args=="lineadj"||args=="line_adj")?4u:
                        (args=="triangleadj"||args=="triangle_adj")?6u:0u;
                    if(!primitiveVertices)return fail(PositionFailure::declaration);
                    continue;
                }
                if(op=="dcl_stream"){
                    if(!sm5||streamZero||args!="m0")return fail(PositionFailure::declaration);
                    streamZero=true;continue;
                }
                if(op=="dcl_outputtopology"||op=="dcl_outputTopology"){
                    if(outputTopology||(args!="pointlist"&&args!="linestrip"&&args!="trianglestrip"))
                        return fail(PositionFailure::declaration);
                    outputTopology=true;continue;
                }
                if(op=="dcl_maxout"||op=="dcl_maxOutputVertexCount"){
                    auto count=args;
                    if(maxEmitted||!number(count,maxEmitted,1024)||!maxEmitted||!count.empty())
                        return fail(PositionFailure::declaration);
                    continue;
                }
                if(op=="dcl_input"||op=="dcl_input_siv"||op=="dcl_input_sgv"){
                    auto comma=args.find(',');
                    Reg reg{};
                    if(!parseReg(args.substr(0,comma),reg,false,true)||reg.kind!='g'||!reg.slot||
                       (declaredInputVertices&&declaredInputVertices!=reg.slot)||
                       (geometryInputs[reg.index]&reg.mask))return fail(PositionFailure::declaration);
                    if(op=="dcl_input"?comma!=S::npos:
                        (op!="dcl_input_siv"||comma==S::npos||trim(args.substr(comma+1))!="position"))
                        return fail(PositionFailure::declaration);
                    declaredInputVertices=reg.slot;geometryInputs[reg.index]|=reg.mask;continue;
                }
                if(op=="dcl_output"||op=="dcl_output_siv"||op=="dcl_output_sgv"){
                    auto comma=args.find(',');
                    Reg reg{};
                    if(!parseReg(args.substr(0,comma),reg,true)||reg.kind!='o'||
                       (geometryOutputs[reg.index]&reg.mask))return fail(PositionFailure::declaration);
                    const auto semantic=comma==S::npos?S{}:trim(args.substr(comma+1));
                    if(op=="dcl_output"){
                        if(comma!=S::npos||reg.index==positionReg)return fail(PositionFailure::declaration);
                    }else if(op=="dcl_output_siv"&&semantic=="position"){
                        if(positionDeclared||reg.index!=positionReg||reg.mask!=15)return fail(PositionFailure::signature);
                        positionDeclared=true;
                    }else if(op!="dcl_output_siv"||(semantic!="clip_distance"&&semantic!="cull_distance"))
                        return fail(PositionFailure::declaration);
                    geometryOutputs[reg.index]|=reg.mask;continue;
                }
            }
            if(op=="dcl_immediateConstantBuffer"||op=="dcl_immediateconstantbuffer"){
                if(icbRows||!immediateRows(args,text,icbRows))return fail(PositionFailure::declaration);
                continue;
            }
            if(op=="dcl_indexableTemp"||op=="dcl_indexabletemp"){
                // Support declared widths 1-4. Bound aggregate storage
                // and keep unused lanes inaccessible, even on relative writes.
                auto decl=args;
                if(!starts(decl,"x"))return fail(PositionFailure::declaration);
                decl.remove_prefix(1);
                unsigned slot=0,rows=0,components=0;
                if(!number(decl,slot,15)||decl.empty()||decl.front()!='[')
                    return fail(PositionFailure::declaration);
                decl.remove_prefix(1);
                if(!number(decl,rows,indexableTempLimit)||!rows||decl.empty()||decl.front()!=']')
                    return fail(PositionFailure::declaration);
                decl=trim(decl.substr(1));
                if(decl.empty()||decl.front()!=',')return fail(PositionFailure::declaration);
                decl=trim(decl.substr(1));
                if(!number(decl,components,4)||!components||!trim(decl).empty()||
                   indexable[slot].rows||rows>indexableTempLimit-usedIndexable)
                    return fail(PositionFailure::declaration);
                indexable[slot]={ordinaryTemps+usedIndexable,rows,(1u<<components)-1u};
                usedIndexable+=rows;
                continue;
            }
            if(op=="dcl_resource_raw"||op=="dcl_resource_structured"||
               op=="dcl_resource_texture3d"||op=="dcl_resource_texture2d"||op=="dcl_resource_texture2darray"){
                if(!sm5&&op!="dcl_resource_texture2d")return fail(PositionFailure::declaration);
                ReadResource r{};
                unsigned slot=0;
                if(op=="dcl_resource_raw"){
                    r.kind=ReadResourceKind::raw;
                    if(!resourceRegister(args,'t',127,slot,false))return fail(PositionFailure::declaration);
                }else if(op=="dcl_resource_structured"){
                    r.kind=ReadResourceKind::structured;
                    auto comma=args.find(',');
                    if(comma==S::npos||!resourceRegister(args.substr(0,comma),'t',127,slot,false))
                        return fail(PositionFailure::declaration);
                    auto stride=trim(args.substr(comma+1));
                    if(!number(stride,r.stride,2048)||!r.stride||r.stride%4||!stride.empty())
                        return fail(PositionFailure::declaration);
                }else{
                    r.kind=op=="dcl_resource_texture2d"?ReadResourceKind::texture2d:
                        op=="dcl_resource_texture2darray"?ReadResourceKind::texture2darray:ReadResourceKind::texture3d;
                    auto decl=args;
                    if(!consume(decl,"(float,float,float,float)")||
                       !resourceRegister(decl,'t',127,slot,false))return fail(PositionFailure::declaration);
                }
                if(resources[slot].kind!=ReadResourceKind::none)return fail(PositionFailure::declaration);
                resources[slot]=r;continue;
            }
            if(op=="dcl_sampler"){
                unsigned slot=0;auto comma=args.find(',');
                if(!sm5||comma==S::npos||!resourceRegister(args.substr(0,comma),'s',15,slot,false)||
                   trim(args.substr(comma+1))!="mode_default"||samplers[slot])return fail(PositionFailure::declaration);
                samplers[slot]=true;continue;
            }
            // Ordinary declarations; relative access is supported only for
            // a non-camera constant buffer with a recognized declaration.
            if(op!="dcl_globalFlags"&&op!="dcl_globalflags"&&op!="dcl_constantbuffer"&&
               op!="dcl_input"&&op!="dcl_input_sgv"&&op!="dcl_input_siv"&&
               op!="dcl_output"&&op!="dcl_output_siv"&&op!="dcl_output_sgv"&&op!="dcl_temps")return fail(PositionFailure::declaration);
            if(op=="dcl_constantbuffer"&&args.find("dynamicIndexed")!=S::npos){
                auto decl=args;
                if(!starts(decl,"cb")&&!starts(decl,"CB"))return fail(PositionFailure::declaration);
                decl.remove_prefix(2);unsigned slot=0,rows=0;
                if(!number(decl,slot,13)||decl.empty()||decl.front()!='[')return fail(PositionFailure::declaration);
                if(!slot)return fail(PositionFailure::dynamicIndex);
                decl.remove_prefix(1);
                if(!number(decl,rows,4096)||!rows||decl.empty()||decl.front()!=']')return fail(PositionFailure::declaration);
                decl=trim(decl.substr(1));
                if(decl.empty()||decl.front()!=','||trim(decl.substr(1))!="dynamicIndexed"||relativeRows[slot])
                    return fail(PositionFailure::declaration);
                relativeRows[slot]=rows;
            }
            continue;
        }
        if(geometry&&!started&&(!primitiveVertices||declaredInputVertices!=primitiveVertices||
           !maxEmitted||!outputTopology||!positionDeclared))return fail(PositionFailure::declaration);
        if(domain&&!started){
            if(!triangleDomain||!domainMask||!positionDeclared)return fail(PositionFailure::declaration);
            for(auto extent:domainInputExtents)
                if(extent>domainControlPoints)return fail(PositionFailure::declaration);
        }
        started=true;
        if(++instructions>4096)return fail(PositionFailure::limit);
        if(geometry&&(op=="emit"||op=="emit_stream"||op=="emitThenCut"||
           op=="emitThenCut_stream"||op=="emitthencut"||op=="emitthencut_stream"||
           op=="cut"||op=="cut_stream")){
            const bool explicitStream=op.size()>=7&&op.substr(op.size()-7)=="_stream";
            // No conditional or variable-count emissions yet. Stream-zero
            // only, no instancing or dynamic vertex addressing. This is
            // an analysis candidate, not proof of actual rasterization.
            if(branchDepth||explicitStream!=streamZero||
               (explicitStream?args!="m0":!args.empty()))return fail(PositionFailure::opcode);
            if(op=="cut"||op=="cut_stream")continue;
            if(++emitted>maxEmitted)return fail(PositionFailure::limit);
            std::uint64_t rows=0;
            for(unsigned i=0;i<output.size();++i){
                if(output[i].initialized!=geometryOutputs[i])return fail(PositionFailure::incomplete);
                for(unsigned lane=0;lane<4;++lane)if(output[i].initialized&(1u<<lane)){
                    if(i==positionReg)rows|=output[i].deps[lane];
                    else emittedOther|=output[i].deps[lane];
                }
            }
            emittedRows|=rows;commonRows=emitted==1?rows:commonRows&rows;
            if(previousReg<output.size()&&previousReg!=positionReg){
                const auto& previous=output[previousReg];std::uint64_t used=0;
                previousMask&=previous.initialized;
                for(unsigned lane=0;lane<3;++lane)if(previous.initialized&(1u<<lane))used|=previous.deps[lane];
                previousUnion|=used;previousCommon=emitted==1?used:previousCommon&used;
            }else previousMask=0;
            // Output registers must be defined anew for the next vertex.
            for(auto& lane:output)lane=Lanes{};
            continue;
        }
        if(op=="loop"){
            // Restrict the first loop contract to a top-level SM5 VS/DS
            // temporary-only body. Do not replay GS emission side effects.
            if(!sm5||geometry||branchDepth||!args.empty()||(loop&&loop->active))
                return fail(PositionFailure::opcode);
            if(!loop)loop.reset(new(std::nothrow) LoopState{});
            if(!loop)return fail(PositionFailure::limit);
            // Reset in place: aggregate assignment from LoopState{} can
            // materialize a second ~34 KiB object on the MSVC stack.
            // Header is fully replaced by state below. Exit is fully
            // replaced on the first break; no stale exit can be joined.
            loop->written.fill(0);
            loop->control=loop->passControl=0;
            loop->exitSeen=loop->passBreak=false;
            loop->active=true;loop->body=text;
            loop->header=state;loop->passes=1;
            continue;
        }
        if(op=="endloop"){
            if(!loop||!loop->active||branchDepth||!args.empty()||!loop->passBreak||!loop->exitSeen)
                return fail(PositionFailure::opcode);
            // Join the first entry and every back-edge. A break may
            // precede a write, so only definite header lanes survive.
            loop->addControl(state);
            joinLanes(state.temp,loop->header.temp);
            const bool stable=sameLanes(state.temp,loop->header.temp)&&
                loop->control==loop->passControl;
            if(stable){
                // Only actual conditional exits reach the following code.
                state=loop->exit;loop->addControl(state);loop->active=false;
            }else{
                if(++loop->passes>16)return fail(PositionFailure::limit);
                loop->header=state;loop->passControl=loop->control;
                loop->passBreak=false;text=loop->body;
            }
            continue;
        }
        if(op=="ret"){
            if(branchDepth||(loop&&loop->active))return fail(PositionFailure::opcode);
            if(!args.empty())return fail(PositionFailure::operand);
            returned=true;continue;
        }
        const bool loopBreak=op=="breakc_nz"||op=="breakc_z";
        if(op=="if_nz"||op=="if_z"||loopBreak){
            if(loopBreak&&(!loop||!loop->active||branchDepth))return fail(PositionFailure::opcode);
            if(!loopBreak&&branchDepth==maxBranchDepth)return fail(PositionFailure::limit);
            // SM4 IF tests a scalar component. Non-camera relative
            // predicates retain their index dependency as control flow.
            Reg condition{};
            if(!parseReg(args,condition,false,geometry,domain)||condition.components!=1)
                return fail(PositionFailure::operand);
            std::uint64_t control=0;
            if(condition.kind=='c'||condition.kind=='i'){
                if(condition.relative||condition.kind=='i'){
                    const auto failure=relativeDependency(condition,control);
                    if(failure!=PositionFailure::none)return fail(failure);
                }else if(condition.slot==0){
                    if(condition.index>=58)return fail(PositionFailure::limit);
                    control=std::uint64_t(1)<<condition.index;
                }
            }else if(condition.kind=='d'){
                if((domainMask&condition.mask)!=condition.mask)return fail(PositionFailure::operand);
            }else if(condition.kind=='k'){
                if((domainPatchInputs[condition.index]&condition.mask)!=condition.mask)
                    return fail(PositionFailure::operand);
            }else if(condition.kind=='p'){
                if(!domainInputValid(condition))return fail(PositionFailure::operand);
            }else if(condition.kind=='g'){
                if(!geometryInputValid(condition))return fail(PositionFailure::operand);
            }else if(condition.kind!='v'){
                Lanes indexed{};
                if(condition.kind=='x'){
                    const auto failure=indexableValue(condition,indexed);
                    if(failure!=PositionFailure::none)return fail(failure);
                }
                if(condition.kind=='x'&&(condition.mask&indexable[condition.slot].mask)!=condition.mask)
                    return fail(PositionFailure::operand);
                const auto& value=condition.kind=='x'?indexed:
                    condition.kind=='r'?temp[condition.index]:output[condition.index];
                if((value.initialized&condition.mask)!=condition.mask)return fail(PositionFailure::uninitialized);
                control=value.deps[condition.swizzle[0]];
            }
            if(loopBreak){
                // Both exit and back-edge are possible. Retain predicate
                // dependencies for the iteration count and every modified
                // lane; join all exit snapshots across fixed-point passes.
                loop->control|=control;loop->passBreak=true;
                if(!loop->exitSeen){loop->exit=state;loop->exitSeen=true;}
                else joinLanes(loop->exit.temp,state.temp);
                continue;
            }
            if(!branches)branches.reset(new(std::nothrow) BranchState[maxBranchDepth]);
            if(!branches)return fail(PositionFailure::limit);
            auto& frame=branches[branchDepth];
            frame.entry=state;
            frame.hasElse=false;
            frame.control=control|(branchDepth?branches[branchDepth-1].control:0);
            ++branchDepth;continue;
        }
        if(op=="else"){
            if(!args.empty()||!branchDepth||branches[branchDepth-1].hasElse)
                return fail(PositionFailure::opcode);
            auto& frame=branches[branchDepth-1];
            frame.thenExit=state;state=frame.entry;frame.hasElse=true;
            continue;
        }
        if(op=="endif"){
            if(!args.empty()||!branchDepth)return fail(PositionFailure::opcode);
            auto& frame=branches[--branchDepth];
            const auto& alternate=frame.hasElse?frame.thenExit:frame.entry;
            // A varying written only on one path is not proven stable.
            // Reject instead of dropping its possible dependency when
            // intersecting definite output initialization at the join.
            for(std::size_t i=0;i<output.size();++i)
                if(output[i].initialized!=alternate.output[i].initialized)
                    return fail(PositionFailure::incomplete);
            joinLanes(temp,alternate.temp);joinLanes(output,alternate.output);
            continue;
        }
        // IMUL/UMUL (high, low), UDIV (quotient, remainder) and
        // SINCOS (sine, cosine) have componentwise dependencies shared
        // by both results. Parse destinations separately and read all
        // sources before writing either result.
        // Do not silently admit SM5-only packing in SM4 or integer
        // opcodes with an unsupported saturation modifier.
        if(sm5PackedOpcode(baseOpcode(op))&&(!sm5||op!=baseOpcode(op)))
            return fail(PositionFailure::opcode);
        ReadResource read{};
        const bool resourceRead=resourceInstruction(line,read,args);
        if(resourceRead&&!sm5&&!(read.op==ReadResourceOp::load&&read.kind==ReadResourceKind::texture2d&&op=="ld"))return fail(PositionFailure::opcode);
        const bool dual=op=="imul"||op=="umul"||op=="udiv"||baseOpcode(op)=="sincos";
        const unsigned count=resourceRead?((read.kind==ReadResourceKind::raw||read.op!=ReadResourceOp::sampleOrBuffer)?2u:
            read.kind==ReadResourceKind::structured?3u:4u):
            dual?(baseOpcode(op)=="sincos"?1u:2u):arity(op);
        if(!count)return fail(PositionFailure::opcode);
        std::array<S,5> operands{};unsigned n=0,depth=0;std::size_t begin=0;
        for(std::size_t i=0;i<=args.size();++i){
            if(i==args.size()||(args[i]==','&&!depth)){
                if(n>=operands.size()||depth)return fail(PositionFailure::operand);
                operands[n++]=trim(args.substr(begin,i-begin));begin=i+1;
            }else if(args[i]=='('){if(++depth>1)return fail(PositionFailure::operand);}
            else if(args[i]==')'){if(!depth)return fail(PositionFailure::operand);--depth;}
        }
        const unsigned sourceBegin=dual?2u:1u;
        if(n!=count+sourceBegin)return fail(PositionFailure::operand);
        unsigned resourceOperand=5,samplerOperand=5;
        if(resourceRead){
            unsigned slot=0;
            resourceOperand=read.kind==ReadResourceKind::structured?3u:2u;
            if(!resourceRegister(operands[resourceOperand],'t',127,slot,true)||
               resources[slot].kind!=read.kind||resources[slot].stride!=read.stride)
                return fail(PositionFailure::operand);
            if(read.op==ReadResourceOp::sampleOrBuffer&&sampledCoordinates(read.kind)){
                samplerOperand=3;
                if(!resourceRegister(operands[samplerOperand],'s',15,slot,false)||!samplers[slot])
                    return fail(PositionFailure::operand);
            }
        }
        std::array<Reg,2> destinations{};
        std::array<std::uint64_t,2> destinationAddressDeps{};
        unsigned destinationCount=0,writeMask=0;
        for(unsigned i=0;i<sourceBegin;++i){
            if(dual&&operands[i]=="null")continue;
            auto& dst=destinations[destinationCount++];
            if(!parseReg(operands[i],dst,true))return fail(PositionFailure::operand);
            if(dst.kind=='x'){
                // Resolve static writes normally. For a relative write,
                // capture the address dependency before any result changes
                // registers; the target may be any element of this array.
                const auto& a=indexable[dst.slot];
                if(!a.rows||dst.index>=a.rows)return fail(PositionFailure::dynamicIndex);
                if((dst.mask&a.mask)!=dst.mask)return fail(PositionFailure::operand);
                if(dst.relative){
                    const auto& address=temp[dst.addressReg];
                    if(!(address.initialized&(1u<<dst.addressLane)))
                        return fail(PositionFailure::uninitialized);
                    destinationAddressDeps[destinationCount-1]=address.deps[dst.addressLane];
                }else{
                    dst.kind='r';dst.index+=a.base;
                }
            }
            writeMask|=dst.mask;
        }
        if(!destinationCount)return fail(PositionFailure::operand);
        // Keep dual-result relative destinations unsupported when both
        // results are live: possible dynamic aliases are not resolved.
        if(destinationCount==2&&(destinations[0].relative||destinations[1].relative))
            return fail(PositionFailure::operand);
        if(destinationCount==2&&destinations[0].kind==destinations[1].kind&&
           destinations[0].index==destinations[1].index&&
           (destinations[0].mask&destinations[1].mask))
            return fail(PositionFailure::operand);
        std::uint64_t deps=0;
        std::array<std::uint64_t,4> laneDeps{};
        // Componentwise operations with a complete source swizzle read
        // only the lanes selected by the destination mask (post-swizzle).
        // Compact source swizzles still use the conservative union.
        // DP2/DP3 read the first 2/3 post-swizzle lanes independently
        // of the destination mask, then replicate the scalar result.
        const auto base=baseOpcode(op);
        const bool shift=base=="ishl"||base=="ishr"||base=="ushr";
        const bool componentwise=dual||shift||componentwiseOpcode(op);
        const unsigned dotWidth=base=="dp2"?2u:base=="dp3"?3u:0u;
        auto uniform=[&](std::uint64_t d) noexcept {deps|=d;for(auto& lane:laneDeps)lane|=d;};
        for(unsigned i=sourceBegin;i<n;++i){
            if(resourceRead&&(i==resourceOperand||i==samplerOperand))continue;
            if(literal(operands[i]))continue;
            Reg src{};if(!parseReg(operands[i],src,false,geometry,domain))return fail(PositionFailure::operand);
            // Shift count is scalar. Keep the older conservative union
            // for other textual forms rather than assuming lane-wise counts.
            const bool scalarCount=shift&&i==sourceBegin+1;
            if(src.kind=='d'){
                if((domainMask&src.mask)!=src.mask)return fail(PositionFailure::operand);
                continue;
            }
            if(src.kind=='k'){
                if((domainPatchInputs[src.index]&src.mask)!=src.mask)
                    return fail(PositionFailure::operand);
                continue;
            }
            if(src.kind=='p'){
                if(!domainInputValid(src))return fail(PositionFailure::operand);
                continue;
            }
            if(src.kind=='v')continue;
            if(src.kind=='g'){
                // Unused source swizzle lanes need not be declared; the
                // conservative union of all named lanes is sufficient
                // for this first bounded geometry analysis.
                if(!geometryInputValid(src))return fail(PositionFailure::operand);
                continue;
            }
            if(src.kind=='c'||src.kind=='i'){
                if(src.relative||src.kind=='i'){
                    std::uint64_t dependency=0;
                    const auto failure=relativeDependency(src,dependency);
                    if(failure!=PositionFailure::none)return fail(failure);
                    // Values from other buffers introduce no direct cb0 row,
                    // but the selected element can depend on its address.
                    uniform(dependency);
                }else if(src.slot==0){
                    if(src.index>=58)return fail(PositionFailure::limit);
                    uniform(std::uint64_t(1)<<src.index);
                }
                continue;
            }
            Lanes indexed{};
            if(src.kind=='x'){
                const auto failure=indexableValue(src,indexed);
                if(failure!=PositionFailure::none)return fail(failure);
            }
            const auto& value=src.kind=='x'?indexed:
                src.kind=='r'?temp[src.index]:output[src.index];
            const bool exactLanes=componentwise&&!scalarCount&&src.components==4;
            // Read-only resources add no direct cb0 row, but every loaded
            // lane depends on the address (or texture coordinates and LOD).
            // Scalar byte/index/LOD operands are conservatively unioned;
            // Texture2D/3D use two/three post-swizzle coordinates;
            // the remaining coordinate lanes cannot affect the sample.
            unsigned required=src.mask;
            // DXBC ld uses post-swizzle X/Y/W for Texture2D: W is
            // mip and Z is ignored. Texture2DArray additionally uses Z
            // for the slice. Resource dimensions use the scalar mip.
            // https://learn.microsoft.com/windows/win32/direct3dhlsl/ld--sm4---asm-
            const unsigned coordMask=read.op==ReadResourceOp::load?
                (read.kind==ReadResourceKind::texture2darray?15u:11u):
                read.op==ReadResourceOp::dimensions?1u:
                ((1u<<sampledCoordinates(read.kind))-1u);
            if(resourceRead&&coordMask&&i==sourceBegin&&src.components==4){
                required=0;
                for(unsigned k=0;k<4;++k)if(coordMask&(1u<<k))required|=1u<<src.swizzle[k];
            }
            if(exactLanes){
                required=0;
                for(unsigned lane=0;lane<4;++lane)
                    if(writeMask&(1u<<lane))required|=1u<<src.swizzle[lane];
            }else if(dotWidth&&src.components==4){
                required=0;
                for(unsigned lane=0;lane<dotWidth;++lane)
                    required|=1u<<src.swizzle[lane];
            }
            if(src.kind=='x'&&(required&indexable[src.slot].mask)!=required)
                return fail(PositionFailure::operand);
            if((value.initialized&required)!=required)return fail(PositionFailure::uninitialized);
            std::uint64_t sourceDeps=0;
            for(unsigned lane=0;lane<4;++lane)if(required&(1u<<lane))sourceDeps|=value.deps[lane];
            deps|=sourceDeps;
            for(unsigned lane=0;lane<4;++lane)
                if(writeMask&(1u<<lane))
                    laneDeps[lane]|=exactLanes?value.deps[src.swizzle[lane]]:sourceDeps;
        }
        // Only the explicitly supported componentwise operations may separate
        // lanes. All other operations retain conservative dependencies.
        // Accumulate before writing, including when a source aliases dst.
        const bool inLoop=loop&&loop->active;
        const auto control=(branchDepth?branches[branchDepth-1].control:0)|(inLoop?loop->control:0);
        for(unsigned i=0;i<destinationCount;++i){
            const auto& dst=destinations[i];
            // Output initialization across variable iteration counts is
            // deliberately outside this first temporary-only contract.
            if(inLoop&&dst.kind=='o')return fail(PositionFailure::opcode);
            if(dst.relative){
                // Weak update: any element may keep its previous value
                // or receive the result. Do not mark uninitialized lanes
                // definitely initialized, even for a singleton array:
                // an index range has not been proven.
                const auto& a=indexable[dst.slot];
                for(unsigned element=0;element<a.rows;++element){
                    auto& out=temp[a.base+element];
                    if(inLoop)loop->written[a.base+element]|=dst.mask;
                    for(unsigned lane=0;lane<4;++lane)if(dst.mask&(1u<<lane))
                        out.deps[lane]|=(componentwise?laneDeps[lane]:deps)|
                            control|destinationAddressDeps[i];
                }
                continue;
            }
            auto& out=dst.kind=='r'?temp[dst.index]:output[dst.index];
            if(inLoop)loop->written[dst.index]|=dst.mask;
            for(unsigned lane=0;lane<4;++lane)if(dst.mask&(1u<<lane))
                out.deps[lane]=(componentwise?laneDeps[lane]:deps)|control;
            out.initialized|=dst.mask;
        }
    }
    if(geometry){
        if(branchDepth||!returned||!emitted)return fail(PositionFailure::incomplete);
        PositionDependencies result{true,emittedRows,PositionFailure::none};
        result.otherOutputRows=emittedOther;result.commonEmittedRows=commonRows;
        result.emittedVertices=emitted;result.previousVaryingMask=previousMask;
        result.previousVaryingRows=previousUnion;result.commonPreviousEmittedRows=previousCommon;return result;
    }
    if(branchDepth||(loop&&loop->active)||!returned||output[positionReg].initialized!=15)return fail(PositionFailure::incomplete);
    if(domain)for(unsigned i=0;i<output.size();++i)
        if(output[i].initialized!=domainOutputs[i])return fail(PositionFailure::incomplete);
    std::uint64_t rows=0;for(auto d:output[positionReg].deps)rows|=d;
    PositionDependencies result{true,rows,PositionFailure::none};
    for(unsigned i=0;i<output.size();++i)if(i!=positionReg)
        for(unsigned lane=0;lane<4;++lane)if(output[i].initialized&(1u<<lane))
            result.otherOutputRows|=output[i].deps[lane];
    if(previousReg<output.size()&&previousReg!=positionReg){
        result.previousVaryingMask=output[previousReg].initialized;
        for(unsigned lane=0;lane<3;++lane)if(output[previousReg].initialized&(1u<<lane))
            result.previousVaryingRows|=output[previousReg].deps[lane];
    }
    return result;
}
// prepareDuniaRasterJitter changes ONLY b0[44], [45] and the XY
// offset in [53]. DS depth Z/W rows [46], [47] are copied unchanged.
// All other-output dependencies (including clip) must avoid changed rows.
// Retain the older conservative mask for the VS/GS and motion policies.
inline bool invariantDomainOutputs(const PositionDependencies& p) noexcept {
    constexpr auto changed=(std::uint64_t(3)<<44)|(std::uint64_t(1)<<53);
    return p.available&&!(p.otherOutputRows&changed);
}
// A conservative dependency candidate, not proof of clip-space algebra,
// exact VS/PS pairing or actual shader execution.
inline bool previousMotionVaryingCandidate(const PositionDependencies& p) noexcept {
    constexpr auto changed=(std::uint64_t(15)<<44)|(std::uint64_t(1)<<53);
    constexpr auto previous=(std::uint64_t(1)<<48)|(std::uint64_t(1)<<49)|(std::uint64_t(1)<<51);
    constexpr auto allowed=(std::uint64_t(15)<<48)|(std::uint64_t(15)<<6);
    return p.available&&(p.previousVaryingMask&7)==7&&
        (p.previousVaryingRows&previous)==previous&&!(p.previousVaryingRows&~allowed)&&
        (!p.emittedVertices||(p.commonPreviousEmittedRows&previous)==previous)&&
        !(p.otherOutputRows&changed);
}
}
