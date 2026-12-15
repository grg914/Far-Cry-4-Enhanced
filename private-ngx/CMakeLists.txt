cmake_minimum_required(VERSION 3.20)
project(FC4PrivateNgxProbe LANGUAGES CXX)
# Deliberately standalone: never included by the root CMakeLists or hosted CI.
option(FC4_NGX_PRIVATE_LICENSE_ACCEPTED "Local authorized SDK use only" OFF)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Private Windows MSVC x64 build only")
endif()
if(NOT FC4_NGX_PRIVATE_LICENSE_ACCEPTED)
  message(FATAL_ERROR "Review NVIDIA's exact SDK license and explicitly opt in")
endif()
set(FC4_NGX_SDK_ROOT "" CACHE PATH "Trusted local NVIDIA/DLSS checkout, exact pinned revision")
if(NOT IS_ABSOLUTE "${FC4_NGX_SDK_ROOT}" OR NOT IS_DIRECTORY "${FC4_NGX_SDK_ROOT}")
  message(FATAL_ERROR "Use an existing absolute SDK directory")
endif()
find_package(Git REQUIRED)
function(check_blob path sha)
  if(NOT EXISTS "${FC4_NGX_SDK_ROOT}/${path}")
    message(FATAL_ERROR "Missing private SDK file: ${path}")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" hash-object --no-filters "${FC4_NGX_SDK_ROOT}/${path}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT rc EQUAL 0 OR NOT "${actual}" STREQUAL "${sha}")
    message(FATAL_ERROR "SDK blob mismatch: ${path}; require original LF/binary bytes")
  endif()
endfunction()
check_blob(include/nvsdk_ngx.h ae6b49174049eed69cc377b2fffd3c901651f764)
check_blob(include/nvsdk_ngx_defs.h 807fa2475e90214f6846b9b4840be92e7bd66b5b)
check_blob(include/nvsdk_ngx_params.h 014d9f4adec600ea3677947b7f98258da9f9c7fc)
check_blob(include/nvsdk_ngx_helpers.h e6a0f2581e1586240821afa7523a65a75654e847)
check_blob(include/nvsdk_ngx_helpers_d3d.h 664f99d95d3f8375304dc558ec601a66635ade7b)
check_blob(include/nvsdk_ngx_helpers_cuda.h 251ba9d5fcf0800bbc3fbb5e8870c61739c6d98a)
set(ngx_lib lib/Windows_x86_64/x64/nvsdk_ngx_s.lib)
set(ngx_dll lib/Windows_x86_64/rel/nvngx_dlss.dll)
check_blob(${ngx_lib} dc416cf7c8c863dd2b3f0edc5f701fcd85c3f4f9)
check_blob(${ngx_dll} 23c4672e4a31ef303e8f98ff4f0d146bd1718ccf)
add_executable(fc4_private_ngx_probe ngx_probe.cpp)
target_compile_features(fc4_private_ngx_probe PRIVATE cxx_std_17)
set_property(TARGET fc4_private_ngx_probe PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
target_compile_definitions(fc4_private_ngx_probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(fc4_private_ngx_probe PRIVATE d3d11 dxgi "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
target_include_directories(fc4_private_ngx_probe PRIVATE "${FC4_NGX_SDK_ROOT}/include")
# Private test output, never a game installation or distributable artifact.
add_custom_command(TARGET fc4_private_ngx_probe POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FC4_NGX_SDK_ROOT}/${ngx_dll}" "$<TARGET_FILE_DIR:fc4_private_ngx_probe>/nvngx_dlss.dll")

# Optional standalone reserved-feature discovery. Never a runtime or game proxy.
option(FC4_NGX_NR_DISCOVERY "Build private standalone NR discovery only" OFF)
if(FC4_NGX_NR_DISCOVERY)
  add_executable(fc4_private_nr_discovery EXCLUDE_FROM_ALL nr_discovery.cpp)
  target_compile_features(fc4_private_nr_discovery PRIVATE cxx_std_17)
  set_property(TARGET fc4_private_nr_discovery PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
  target_compile_options(fc4_private_nr_discovery PRIVATE /analyze /we6011 /we6001)
  target_compile_definitions(fc4_private_nr_discovery PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_include_directories(fc4_private_nr_discovery PRIVATE "${FC4_NGX_SDK_ROOT}/include")
  option(FC4_NGX_NR_NATIVE11_ONLY "Compile only the D3D11 NR host path; D3D12 comparison opt-in" ON)
  target_link_libraries(fc4_private_nr_discovery PRIVATE d3d11 dxgi bcrypt "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
  if(FC4_NGX_NR_NATIVE11_ONLY)
    target_compile_definitions(fc4_private_nr_discovery PRIVATE FC4_NR_NATIVE11_ONLY=1)
  else()
    target_link_libraries(fc4_private_nr_discovery PRIVATE d3d12 d3dcompiler)
  endif()
  option(FC4_NGX_NR_PUBLIC_EXECUTION "Isolated experimental native D3D11 NR/SR evaluation using public general SDK, default OFF" OFF)
  if(FC4_NGX_NR_PUBLIC_EXECUTION)
    if(NOT FC4_NGX_NR_NATIVE11_ONLY)
      message(FATAL_ERROR "Public NR execution candidate is D3D11-only")
    endif()
    target_compile_definitions(fc4_private_nr_discovery PRIVATE FC4_NR_PUBLIC_EXECUTION=1)
  endif()
  # Separate public D3D12 comparison after actual D3D11 Create refusal.
  # Never enables the native game runtime or the public native test route.
  option(FC4_NGX_NR_PUBLIC_D3D12_COMPARISON "Isolated public D3D12 NR comparison; default OFF" OFF)
  if(FC4_NGX_NR_PUBLIC_D3D12_COMPARISON)
    if(FC4_NGX_NR_NATIVE11_ONLY OR FC4_NGX_NR_PUBLIC_EXECUTION)
      message(FATAL_ERROR "D3D12 comparison requires a separate non-native-only build")
    endif()
    target_compile_definitions(fc4_private_nr_discovery PRIVATE FC4_NR_PUBLIC_D3D12_COMPARISON=1)
  endif()
  # Optional licensed Remix NR definitions: never fetch, copy or redistribute.
  # Caller supplies exact locally reviewed header digest; no guessed keys.
  set(FC4_NGX_NR_DEFS_ROOT "" CACHE PATH "Authorized local NR SDK package root")
  set(FC4_NGX_NR_DEFS_SHA256 "" CACHE STRING "Reviewed SHA256 of local nvsdk_ngx_defs_dlssnr.h")
  if(FC4_NGX_NR_DEFS_ROOT)
    if(NOT IS_ABSOLUTE "${FC4_NGX_NR_DEFS_ROOT}" OR
       NOT EXISTS "${FC4_NGX_NR_DEFS_ROOT}/LICENSE.txt" OR
       NOT EXISTS "${FC4_NGX_NR_DEFS_ROOT}/include/nvsdk_ngx_defs_dlssnr.h")
      message(FATAL_ERROR "Use an authorized local NR package with its license and definitions")
    endif()
    file(SHA256 "${FC4_NGX_NR_DEFS_ROOT}/include/nvsdk_ngx_defs_dlssnr.h" actual_nr_defs_sha256)
    string(TOLOWER "${FC4_NGX_NR_DEFS_SHA256}" expected_nr_defs_sha256)
    if(NOT "${actual_nr_defs_sha256}" STREQUAL "${expected_nr_defs_sha256}")
      message(FATAL_ERROR "NR definition digest mismatch or missing reviewed digest")
    endif()
    # Include only the explicit NR definitions header via an absolute macro;
    # do not allow supplemental general NGX headers to shadow the pinned SDK.
    file(TO_CMAKE_PATH "${FC4_NGX_NR_DEFS_ROOT}/include/nvsdk_ngx_defs_dlssnr.h" nr_defs_file)
    target_compile_definitions(fc4_private_nr_discovery PRIVATE FC4_NR_CAPABILITY_DEFS=1 "FC4_NR_DEFS_FILE=\"${nr_defs_file}\"")
  endif()
  set_target_properties(fc4_private_nr_discovery PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/nr-discovery")
endif()

# Optional isolated Latewarp discovery, no private NR headers, no D3D12 or Streamline.
option(FC4_NGX_LATEWARP_DISCOVERY "Build private standalone D3D11 Latewarp discovery" OFF)
if(FC4_NGX_LATEWARP_DISCOVERY)
  add_executable(fc4_private_latewarp_discovery EXCLUDE_FROM_ALL latewarp_discovery.cpp)
  target_compile_features(fc4_private_latewarp_discovery PRIVATE cxx_std_17)
  set_property(TARGET fc4_private_latewarp_discovery PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
  target_compile_options(fc4_private_latewarp_discovery PRIVATE /analyze /we6011 /we6001)
  target_compile_definitions(fc4_private_latewarp_discovery PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  option(FC4_NGX_LATEWARP_PUBLIC_EXECUTION "Isolated experimental native D3D11 Frame Warp synthetic evaluation, default OFF" OFF)
  if(FC4_NGX_LATEWARP_PUBLIC_EXECUTION)
    target_compile_definitions(fc4_private_latewarp_discovery PRIVATE FC4_LATEWARP_PUBLIC_EXECUTION=1)
  endif()
  target_include_directories(fc4_private_latewarp_discovery PRIVATE "${FC4_NGX_SDK_ROOT}/include")
  target_link_libraries(fc4_private_latewarp_discovery PRIVATE d3d11 dxgi d3dcompiler bcrypt wintrust crypt32 "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
  set_target_properties(fc4_private_latewarp_discovery PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/latewarp-discovery")
endif()

# Source-only private backend, excluded from hosted CI. Common public
# Streamline headers supply types; no Streamline runtime is loaded.
option(FC4_NGX_FRAME_BACKEND "Build private NGX frame backend" OFF)
if(FC4_NGX_FRAME_BACKEND)
  if(NOT EXISTS "${STREAMLINE_INCLUDE_DIR}/sl_dlss.h")
    message(FATAL_ERROR "Set STREAMLINE_INCLUDE_DIR to the existing pinned public headers")
  endif()
  # Match the existing private SDK probe's static CRT for final linking.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_subdirectory(.. fc4-common EXCLUDE_FROM_ALL)
  add_library(fc4_ngx_frame STATIC ngx_frame_session.cpp)
  target_compile_features(fc4_ngx_frame PUBLIC cxx_std_17)
  # Analyze the exact SDK-linked source locally. Critical null/uninitialized
  # pointer diagnostics are errors, without suppressing other diagnostics.
  target_compile_options(fc4_ngx_frame PRIVATE /analyze /we6011 /we6001)
  # SHA256 derived from the already checked exact Git blob, not an
  # unverified hard-coded digest. Runtime opens the staged copy by this hash.
  file(SHA256 "${FC4_NGX_SDK_ROOT}/${ngx_dll}" ngx_runtime_sha256)
  target_compile_definitions(fc4_ngx_frame PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN FC4_NGX_PINNED_DLL_SHA256="${ngx_runtime_sha256}")
  target_include_directories(fc4_ngx_frame PRIVATE "${FC4_NGX_SDK_ROOT}/include")
  target_link_libraries(fc4_ngx_frame PUBLIC fc4_streamline_loader PRIVATE d3d11 dxgi "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
  # Compile-only private candidate. No linkage into active proxy, no automatic
  # selection; explicit target to catch SDK ABI/build errors before live tests.
  option(FC4_NGX_HYBRID_PRE_CANDIDATE "Build private Pre-SR Hybrid backend candidate" OFF)
  if(FC4_NGX_HYBRID_PRE_CANDIDATE)
    add_library(fc4_ngx_hybrid_pre STATIC EXCLUDE_FROM_ALL hybrid_pre_backend.cpp)
    target_compile_features(fc4_ngx_hybrid_pre PRIVATE cxx_std_17)
    target_compile_options(fc4_ngx_hybrid_pre PRIVATE /analyze /we6011 /we6001)
    target_compile_definitions(fc4_ngx_hybrid_pre PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_include_directories(fc4_ngx_hybrid_pre PRIVATE "${FC4_NGX_SDK_ROOT}/include")
    target_link_libraries(fc4_ngx_hybrid_pre PRIVATE fc4_streamline_loader d3d11 d3d12 dxgi d3dcompiler bcrypt "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
    add_executable(fc4_ngx_hybrid_link_check EXCLUDE_FROM_ALL hybrid_backend_link_check.cpp)
    target_compile_features(fc4_ngx_hybrid_link_check PRIVATE cxx_std_17)
    target_compile_definitions(fc4_ngx_hybrid_link_check PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(fc4_ngx_hybrid_link_check PRIVATE fc4_ngx_hybrid_pre)
    add_executable(fc4_ngx_hybrid_warp_qualification EXCLUDE_FROM_ALL hybrid_latewarp_qualification.cpp)
    target_compile_features(fc4_ngx_hybrid_warp_qualification PRIVATE cxx_std_17)
    target_compile_definitions(fc4_ngx_hybrid_warp_qualification PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(fc4_ngx_hybrid_warp_qualification PRIVATE /analyze /we6011 /we6001)
    target_link_libraries(fc4_ngx_hybrid_warp_qualification PRIVATE fc4_ngx_hybrid_pre d3d11 dxgi d3dcompiler)
    set_target_properties(fc4_ngx_hybrid_warp_qualification PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/hybrid-warp")
    add_custom_target(FC4HybridPrivateChecks
      COMMAND "$<TARGET_FILE:fc4_ngx_hybrid_link_check>"
      DEPENDS fc4_ngx_hybrid_link_check fc4_ngx_hybrid_warp_qualification VERBATIM USES_TERMINAL)
  endif()
  # Direct DLAA route (docs/direct-dlaa-route.md): standalone d3d11.dll proxy
  # with the NGX backend. Exclusive with the historical private proxy.
  option(FC4_DIRECT_DLAA "Build the direct DLAA d3d11.dll proxy (private, not distributable)" OFF)
  option(FC4_DIRECT_HYBRID_EXPERIMENT "Link experimental NR/SR backend into private direct proxy; runtime consent also required" OFF)
  if(FC4_DIRECT_HYBRID_EXPERIMENT AND (NOT FC4_DIRECT_DLAA OR NOT FC4_NGX_HYBRID_PRE_CANDIDATE))
    message(FATAL_ERROR "Hybrid experiment requires direct private proxy and candidate backend")
  endif()
  if(FC4_DIRECT_DLAA)
    if(FC4_NGX_PRIVATE_PROXY)
      message(FATAL_ERROR "FC4_DIRECT_DLAA and FC4_NGX_PRIVATE_PROXY are exclusive")
    endif()
    add_subdirectory(../native-runtime fc4-native EXCLUDE_FROM_ALL)
    add_library(FC4DirectDlaaProxy SHARED ../direct-dlaa/direct_proxy.cpp ../direct-dlaa/direct_proxy.def direct_ngx_backend.cpp)
    target_compile_features(FC4DirectDlaaProxy PRIVATE cxx_std_17)
    target_compile_options(FC4DirectDlaaProxy PRIVATE /analyze /we6011 /we6001)
    target_compile_definitions(FC4DirectDlaaProxy PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN FC4_NGX_PINNED_DLL_SHA256="${ngx_runtime_sha256}")
    target_include_directories(FC4DirectDlaaProxy PRIVATE "${FC4_NGX_SDK_ROOT}/include")
    target_link_libraries(FC4DirectDlaaProxy PRIVATE FC4DirectRuntime fc4_streamline_loader d3d11 dxgi bcrypt "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
    if(FC4_DIRECT_HYBRID_EXPERIMENT)
      target_compile_definitions(FC4DirectDlaaProxy PRIVATE FC4_DIRECT_HYBRID_EXPERIMENT=1)
      target_link_libraries(FC4DirectDlaaProxy PRIVATE fc4_ngx_hybrid_pre)
    endif()
    set_target_properties(FC4DirectDlaaProxy PROPERTIES OUTPUT_NAME d3d11 RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/direct-proxy" ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/direct-proxy")
    # Regressions run before any binary leaves the build tree.
    add_custom_target(FC4DirectDlaaChecks
      COMMAND "$<TARGET_FILE:direct_dlaa_core_test>"
      COMMAND "$<TARGET_FILE:warp_direct_dlaa_test>"
      COMMAND "$<TARGET_FILE:warp_direct_dlaa_test>" native
      COMMAND "$<TARGET_FILE:enhanced_menu_test>"
      COMMAND "$<TARGET_FILE:neural_rendering_menu_test>"
      # Unsupported presentation APIs return 77. Only CTest knows how
      # to distinguish that result from a failed assertion.
      COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}/fc4-native" -C "$<CONFIG>" --output-on-failure --no-tests=error -R "^native_warp_(dx12_present|directcomposition)$"
      COMMAND "$<TARGET_FILE:warp_subres_color_test>"
      VERBATIM USES_TERMINAL)
    add_dependencies(FC4DirectDlaaChecks FC4DirectDlaaProxy warp_direct_dlaa_test direct_dlaa_core_test enhanced_menu_test neural_rendering_menu_test warp_dx12_present_test warp_dcomp_test warp_subres_color_test)
    if(FC4_DIRECT_HYBRID_EXPERIMENT)
      add_custom_target(FC4HybridProxyChecks
        COMMAND "$<TARGET_FILE:hybrid_launch_policy_test>"
        COMMAND "$<TARGET_FILE:hybrid_guide_policy_test>"
        COMMAND "$<TARGET_FILE:warp_hybrid_guides_test>"
      COMMAND "$<TARGET_FILE:warp_latewarp_capture_test>"
      COMMAND "$<TARGET_FILE:latewarp_parameter_contract_test>"
      COMMAND "$<TARGET_FILE:latewarp_camera_policy_test>"
      COMMAND "$<TARGET_FILE:warp_latewarp_camera_test>"
        COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}/fc4-native" -C "$<CONFIG>" --output-on-failure --no-tests=error -R "^native_warp_hybrid_backend_inputs$"
        DEPENDS FC4DirectDlaaChecks FC4HybridPrivateChecks hybrid_launch_policy_test hybrid_guide_policy_test warp_hybrid_guides_test warp_hybrid_transport_test warp_latewarp_capture_test latewarp_parameter_contract_test latewarp_camera_policy_test warp_latewarp_camera_test
        VERBATIM USES_TERMINAL)
    endif()
  endif()
  option(FC4_NGX_PRIVATE_PROXY "Build explicit-host private NGX proxy (not a release kit)" OFF)
  option(FC4_NGX_PRIVATE_PERMISSIVE_DIAGNOSTIC "Private opt-in partial-raster camera-only experiment; never distribute" OFF)
  if(FC4_NGX_PRIVATE_PERMISSIVE_DIAGNOSTIC AND NOT FC4_NGX_PRIVATE_PROXY)
    message(FATAL_ERROR "Permissive diagnostic requires the private proxy")
  endif()
  if(FC4_NGX_PRIVATE_PROXY)
    add_subdirectory(../native-runtime fc4-native EXCLUDE_FROM_ALL)
    # Only the private opt-in proxy gets these exports and the SDK linkage.
    # The hosted diagnostic proxy remains unchanged and SDK-free.
    target_sources(FC4D3D11Proxy PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ngx_proxy_host.cpp")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/ngx_proxy_host.cpp"
      TARGET_DIRECTORY FC4D3D11Proxy PROPERTIES COMPILE_OPTIONS "/analyze;/we6011;/we6001")
    target_compile_definitions(FC4D3D11Proxy PRIVATE FC4_PRIVATE_NGX_PROXY NOMINMAX WIN32_LEAN_AND_MEAN)
    if(FC4_NGX_PRIVATE_PERMISSIVE_DIAGNOSTIC)
      foreach(target FC4D3D11Proxy FC4Enhanced fc4_adapter)
        target_compile_definitions(${target} PRIVATE FC4_PRIVATE_PERMISSIVE_DIAGNOSTIC FC4_PRIVATE_PROTOTYPE_LIVE)
      endforeach()
      include("${CMAKE_CURRENT_SOURCE_DIR}/prototype_checks.cmake")
    endif()
    target_link_libraries(FC4D3D11Proxy PRIVATE fc4_ngx_frame FC4Enhanced)
    add_custom_target(FC4PrivateNgxProxy
      DEPENDS FC4D3D11Proxy FC4Enhanced FC4D3D11Bridge
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:FC4Enhanced>" "$<TARGET_FILE_DIR:FC4D3D11Proxy>"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:FC4D3D11Bridge>" "$<TARGET_FILE_DIR:FC4D3D11Proxy>")
    # The authorized runtime is kept in the separately configured SDK
    # directory; never copy vendor binaries into the public proxy output.
  endif()
endif()
