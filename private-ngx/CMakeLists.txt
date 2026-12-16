cmake_minimum_required(VERSION 3.20)
project(FC4PrivateNgx LANGUAGES CXX)
# Private build of the direct proxy with the NGX backend (build_private_proxy.ps1).
# Never included by the root CMakeLists or hosted CI.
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
file(SHA256 "${FC4_NGX_SDK_ROOT}/${ngx_dll}" ngx_runtime_sha256)

# Private backends, excluded from hosted CI. Public Streamline headers supply
# matrix types; no Streamline runtime is loaded by the NGX backend.
option(FC4_NGX_FRAME_BACKEND "Build private NGX frame backend" OFF)
if(FC4_NGX_FRAME_BACKEND)
  if(NOT EXISTS "${STREAMLINE_INCLUDE_DIR}/sl_dlss.h")
    message(FATAL_ERROR "Set STREAMLINE_INCLUDE_DIR to the existing pinned public headers")
  endif()
  # Static CRT: the proxy must not depend on a VC++ redistributable.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_subdirectory(.. fc4-common EXCLUDE_FROM_ALL)
  # Hybrid backend (DLSS NR + SR), linked only with -HybridExperiment.
  option(FC4_NGX_HYBRID_PRE_CANDIDATE "Build private Hybrid backend" OFF)
  if(FC4_NGX_HYBRID_PRE_CANDIDATE)
    add_library(fc4_ngx_hybrid_pre STATIC EXCLUDE_FROM_ALL hybrid_pre_backend.cpp)
    target_compile_features(fc4_ngx_hybrid_pre PRIVATE cxx_std_17)
    target_compile_options(fc4_ngx_hybrid_pre PRIVATE /analyze /we6011 /we6001)
    target_compile_definitions(fc4_ngx_hybrid_pre PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_include_directories(fc4_ngx_hybrid_pre PRIVATE "${FC4_NGX_SDK_ROOT}/include")
    target_link_libraries(fc4_ngx_hybrid_pre PRIVATE fc4_streamline_loader d3d11 d3d12 dxgi d3dcompiler bcrypt "${FC4_NGX_SDK_ROOT}/${ngx_lib}")
  endif()
  # Direct DLAA route (docs/direct-dlaa-route.md): standalone d3d11.dll proxy
  # with the NGX backend.
  option(FC4_DIRECT_DLAA "Build the direct DLAA d3d11.dll proxy (private, not distributable)" OFF)
  option(FC4_DIRECT_HYBRID_EXPERIMENT "Link experimental NR/SR backend into private direct proxy; runtime consent also required" OFF)
  if(FC4_DIRECT_HYBRID_EXPERIMENT AND (NOT FC4_DIRECT_DLAA OR NOT FC4_NGX_HYBRID_PRE_CANDIDATE))
    message(FATAL_ERROR "Hybrid experiment requires direct private proxy and candidate backend")
  endif()
  if(FC4_DIRECT_DLAA)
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
        DEPENDS FC4DirectDlaaChecks hybrid_launch_policy_test hybrid_guide_policy_test warp_hybrid_guides_test warp_hybrid_transport_test warp_latewarp_capture_test latewarp_parameter_contract_test latewarp_camera_policy_test warp_latewarp_camera_test
        VERBATIM USES_TERMINAL)
    endif()
  endif()
endif()
