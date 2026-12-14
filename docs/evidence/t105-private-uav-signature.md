# T105 — Fix private NR D3D12 UAV compilation
Owner FC4-NeuralExecution-6554c0ed2cf2-fd6a0b02.zip: source T104
6554c0ed2cf2a255ba1c543d64d0a997377d4b16, runtime_pairs_staged=true,
CMake configure completed, compiled=false, tests empty, no game launch.
MSBuild 18.13.1, Windows SDK 10.0.26100.0, C2660 at hybrid_pre_backend.cpp
272 and 297: ID3D12Device::CreateUnorderedAccessView takes four arguments.
Both are typed FP16 Texture2D UAVs; no counter resource is needed.
Pass nullptr for pCounterResource and explicit &uv for pDesc in both calls.
Keep descriptors, heap layout, poison clear, guard, SR/NR transport and
temporal campaign unchanged. Reviewed all CreateUnorderedAccessView calls
in the private hybrid/NR/latewarp C++ sources: other D3D12 calls already
have four arguments; the three-argument D3D11 call in nr_discovery is valid.
T104 public CI 49366409355 succeeded; private compile is distinct.
No proprietary binaries added. No private compiler or RTX execution here.
Retry existing RemainingEvidence campaign from clean updated gpt-test.
Return new ZIP even if compilation or execution fails.
