#pragma once
#include "bootstrap.hpp"
namespace fc4native {
HRESULT writeDiagnosticReport(const wchar_t* path,const FC4FrameEvidence* frames,UINT count,
    UINT created,bool watching,UINT captureState,const FC4ConstantSample* sample,const FC4ShaderStats* stats=nullptr,const FC4TxaaUsage* txaa=nullptr,const FC4CandidateUsage* candidates=nullptr,const FC4ConsumerLinks* consumers=nullptr) noexcept;
}
