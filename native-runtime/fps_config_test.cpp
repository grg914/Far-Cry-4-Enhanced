#include "fps_config.hpp"
using namespace fc4native;
int main(){
    const std::string original="# unchanged\r\nupscaler=native\r\n fps_overlay \t= off \t\r\nfov_scale_pct=130";
    const std::string expected="# unchanged\r\nupscaler=native\r\n fps_overlay \t= fps \t\r\nfov_scale_pct=130";
    FpsConfigField f{};std::string out;
    if(findFpsConfigField(original,f)!=FpsConfigResult::ok||f.mode||f.length!=3||
       editFpsConfig(original,1,out)!=FpsConfigResult::ok||out!=expected)return 1;
    if(editFpsConfig(out,0,out)!=FpsConfigResult::ok||out!=original)return 2;
    if(editFpsConfig(original,0,out)!=FpsConfigResult::ok||out!=original)return 3;
    for(auto bad:{"","fps_overlay=","fps_overlay=OFF","fps_overlay=off\nfps_overlay=fps\n",
                  "fps_overlay=off\rbad","fps_overlay=off\r","fps_overlay=off\ninvalid","x=off"})
        if(editFpsConfig(bad,1,out)!=FpsConfigResult::invalid||out!=original)return 4;
    for(auto pending:{"fps_overlay=on\n","fps_overlay=fps_latency\n"})
        if(editFpsConfig(pending,1,out)!=FpsConfigResult::unsupported||out!=original)return 5;
    if(editFpsConfig(original,2,out)!=FpsConfigResult::unsupported||out!=original)return 6;
    if(editFpsConfig(std::string("fps_overlay=off\0",16),1,out)!=FpsConfigResult::invalid)return 7;
    if(editFpsConfig(std::string(maxFpsConfig+1,' '),1,out)!=FpsConfigResult::invalid)return 8;
    if(editFpsConfig("# fps_overlay=on\nfps_overlay=off\n",1,out)!=FpsConfigResult::ok||
       out!="# fps_overlay=on\nfps_overlay=fps\n")return 9;
    return 0;
}
