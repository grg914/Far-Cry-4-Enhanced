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
};
inline bool materialNativeParity(std::string_view code,unsigned position,NativeParityDiagnostic* diagnostic=nullptr) noexcept {
    using namespace position_detail;
    if(diagnostic)*diagnostic={};
    if(position>=32||code.empty()||code.size()>1024*1024)return false;
    if(code.back()=='\0')code.remove_suffix(1);
    // 1/2 integer X/Y, 3/4 parity X/Y. Zero is untracked, including
    // the boolean after an exact equality. No indirect registers.
    std::array<std::array<unsigned char,4>,256> tags{};
    bool header=false,body=false,returned=false,positionDecl=false;
    unsigned lines=0,conversions=0,equalities=0;
    const auto plain=[](S s)noexcept{return !s.empty()&&s.front()!='-'&&s.find('|')==S::npos;};
    const auto ones=[](S s)noexcept{
        if(!starts(s,"l(")||s.back()!=')')return false;
        s.remove_prefix(2);s.remove_suffix(1);
        unsigned n=0;
        while(!s.empty()){
            auto comma=s.find(',');auto x=trim(s.substr(0,comma));
            if(++n>4)return false;
            const bool one=x=="1"||x=="0x00000001"||x=="0x1";
            if(n<=2&&!one)return false;
            if(n>2&&!one&&x!="0"&&x!="0x00000000"&&x!="0x0")return false;
            if(comma==S::npos){s={};break;}s.remove_prefix(comma+1);
            if(s.empty())return false;
        }
        return n==1||n==4;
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
                auto operand=args.substr(prefix.size());const auto comma=operand.find(',');
                Reg input{};
                if(comma==S::npos||trim(operand.substr(comma+1))!="position"||
                    !parseReg(trim(operand.substr(0,comma)),input,false)||input.kind!='v'||input.index!=position||
                    !(input.mask&1)||!(input.mask&2))return false;
                positionDecl=true;
            }else if(op=="dcl_constantbuffer"){
                if(args.find("dynamicIndexed")!=S::npos||args.find("immediateIndexed")==S::npos)return false;
            }else if(op!="dcl_globalFlags"&&op!="dcl_globalflags"&&op!="dcl_temps"&&op!="dcl_output"&&
                !starts(op,"dcl_input_ps")&&!starts(op,"dcl_resource")&&op!="dcl_sampler")return false;
            // Reject sample/centroid input modes in this narrow proof.
            if(starts(op,"dcl_input_ps")&&(args.find("sample")!=S::npos||args.find("centroid")!=S::npos))return false;
            continue;
        }
        body=true;
        if(op=="ret"){if(!args.empty())return false;returned=true;continue;}
        const bool sample=op=="sample"||op=="sample_indexable(texture2d)(float,float,float,float)";
        const bool sampleL=op=="sample_l"||op=="sample_l_indexable(texture2d)(float,float,float,float)";
        const auto a=arity(op);
        const unsigned count=sample?4u:sampleL?5u:a?a+1:0u;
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
            if(q.kind=='v'&&q.index==position)return true;
            if(q.kind=='r')for(unsigned k=0;k<4;++k)if((q.mask&(1u<<k))&&tags[q.index][k])return true;
            return false;
        };
        bool used=false;
        for(unsigned i=1;i<n;++i){
            if((sample||sampleL)&&(i==2||i==3)){
                if(!materialSampleOperand(parts[i],i==2?'t':'s',i==2?127u:15u))return false;
                continue;
            }
            if(literal(parts[i]))continue;
            if(!parseReg(parts[i],reg[i],false)||reg[i].relative||
                (reg[i].kind!='v'&&reg[i].kind!='r'&&reg[i].kind!='c'))return false;
            // No access to the patched motion offset in the parity proof.
            if(reg[i].kind=='c'&&!reg[i].slot&&reg[i].index==53)return false;
            used|=sensitive(i);
        }
        std::array<unsigned char,4> next{};
        if(used){
            const auto& dst=reg[0];
            if(op=="ftoi"&&dst.kind=='r'&&dst.mask==3&&reg[1].kind=='v'&&reg[1].index==position&&
                plain(parts[1])&&reg[1].components>=2&&reg[1].swizzle[0]==0&&reg[1].swizzle[1]==1){
                next[0]=1;next[1]=2;++conversions;
            }else if(op=="and"&&dst.kind=='r'&&dst.mask==3){
                const unsigned t=reg[1].kind=='r'?1:2,l=t==1?2:1;
                const auto& q=reg[t];
                if(q.kind!='r'||!plain(parts[t])||q.components<2||!ones(parts[l])||
                    tags[q.index][q.swizzle[0]]!=1||tags[q.index][q.swizzle[1]]!=2)return false;
                next[0]=3;next[1]=4;
            }else if(op=="ieq"&&dst.kind=='r'&&dst.mask&&!(dst.mask&(dst.mask-1))){
                const auto& x=reg[1];const auto& y=reg[2];
                if(x.kind!='r'||y.kind!='r'||!plain(parts[1])||!plain(parts[2])||
                    !x.mask||(x.mask&(x.mask-1))||!y.mask||(y.mask&(y.mask-1)))return false;
                const auto tx=tags[x.index][x.swizzle[0]],ty=tags[y.index][y.swizzle[0]];
                if(!((tx==3&&ty==4)||(tx==4&&ty==3)))return false;
                ++equalities;
            }else return false;
        }
        if(reg[0].kind=='r')for(unsigned k=0;k<4;++k)
            if(reg[0].mask&(1u<<k))tags[reg[0].index][k]=next[k];
    }
    const bool complete=header&&positionDecl&&returned&&conversions&&equalities;
    if(complete&&diagnostic)*diagnostic={};
    return complete;
}
}
