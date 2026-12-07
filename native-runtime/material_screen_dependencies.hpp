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
}
