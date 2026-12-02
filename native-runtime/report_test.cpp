#include "report.hpp"
#include <cstring>
#include <string>
int main(){
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"fc4",0,path))return 1;
    DeleteFileW(path);
    FC4FrameEvidence e{};
    const char sha[]="0512721bb227d75f92113cc1cd2f873ff268d2fc6a7dbe6adc2f60f6b63cd696";
    std::memcpy(e.temporal.shaderSha256,sha,65);e.temporal.matchKind=FC4MatchSignature;e.temporal.constantBytes=112;
    for(unsigned i=0;i<5;++i){e.temporal.width[i]=128;e.temporal.height[i]=72;e.temporal.samples[i]=1;e.temporal.format[i]=10;}
    e.backBuffer={192,108,1,28};
    e.temporal.passGeometryKnown=TRUE;e.temporal.sampledDepthSlot=8;e.temporal.sampledDepth={128,72,1,41};
    e.temporal.viewportCount=1;e.temporal.viewportValid=TRUE;e.temporal.renderTargetCount=1;
    e.temporal.viewport[2]=128;e.temporal.viewport[3]=72;e.temporal.viewport[5]=1;
    e.temporal.drawKind=FC4DrawIndexedInstanced;e.temporal.elementCount=6;e.temporal.instanceCount=3;
    e.temporal.drawOrdinal=123;e.presentationInterval=4;e.temporal.constantCaptureTracked=TRUE;e.temporal.constantCaptureSubmitted=TRUE;
    FC4ConstantSample sample{};std::memcpy(sample.sha256,sha,65);sample.bytes[0]=0xab;
    using fc4native::writeDiagnosticReport;
    if(SUCCEEDED(writeDiagnosticReport(path,&e,33,1,true,FC4ConstantsReady,&sample)))return 2;
    FC4TxaaUsage txaa{};txaa.bindingBudget=100000;txaa.bindingEpisodes=20;txaa.modes[5]={1,3,2};
    FC4CandidateUsage candidates{};candidates.bindingBudget=1000000;candidates.bindingEpisodes=20;candidates.count=1;
    std::memcpy(candidates.rows[0].sha256,sha,65);candidates.rows[0].created=1;candidates.rows[0].bindings=4;candidates.rows[0].drawEpisodes=2;
    e.temporal.constantCaptureSubmitted=FALSE;
    if(SUCCEEDED(writeDiagnosticReport(path,&e,1,1,true,FC4ConstantsReady,&sample)))return 8;
    if(FAILED(writeDiagnosticReport(path,&e,1,1,true,FC4ConstantsFailed,nullptr)))return 10;
    DeleteFileW(path);
    e.temporal.constantCaptureSubmitted=TRUE;
    if(FAILED(writeDiagnosticReport(path,&e,1,1,true,FC4ConstantsFailed,nullptr)))return 11;
    DeleteFileW(path);
    e.temporal.constantCaptureSubmitted=TRUE;
    e.temporal.commandOrdinal=124;
    FC4FrameEvidence repeated[]{e,e};repeated[1].temporal.drawOrdinal=124;repeated[1].temporal.constantCaptureSubmitted=FALSE;
    if(SUCCEEDED(writeDiagnosticReport(path,repeated,2,1,true,FC4ConstantsReady,&sample)))return 9;
    if(FAILED(writeDiagnosticReport(path,&e,1,1,true,FC4ConstantsReady,&sample,nullptr,&txaa,&candidates)))return 3;
    if(SUCCEEDED(writeDiagnosticReport(path,&e,1,2,true,FC4ConstantsReady,&sample)))return 4;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 5;
    char bytes[4096]{};DWORD n=0;BOOL ok=ReadFile(f,bytes,sizeof(bytes)-1,&n,nullptr);CloseHandle(f);DeleteFileW(path);
    if(!ok||!n)return 6;
    std::string s(bytes,n);
    if(s.find("\"created_shaders\":1")==std::string::npos||s.find("\"hex\":\"ab00")==std::string::npos||
       s.find("\"backbuffer\":{\"width\":192,\"height\":108")==std::string::npos||
       s.find("\"mode\":5,\"created\":1,\"bindings\":3,\"draw_episodes\":2")==std::string::npos||
       s.find("\"sampled_depth_slot\":8")==std::string::npos||
       s.find("\"viewport\":[0,0,128,72,0,1]")==std::string::npos||
       s.find("\"draw\":{\"kind\":4,\"elements\":6,\"instances\":3}")==std::string::npos||
       s.find("\"candidate_usage\":{\"binding_budget\":1000000")==std::string::npos||
       s.find("\"draw_ordinal\":123,\"presentation_interval\":4,\"constant_capture_submitted\":true")==std::string::npos||
       s.find("\"observation_index\":0")==std::string::npos)return 7;
    return 0;
}
