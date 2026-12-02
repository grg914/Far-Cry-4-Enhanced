#include "hdr_output_policy.hpp"
int main(){
    for(unsigned mask=0;mask<16;++mask)
        if(fc4native::allowScRgbOutput(mask&1,mask&2,mask&4,mask&8)!=(mask==15))return 1;
    return 0;
}
