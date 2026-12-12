# Included by the private parent project only after both child projects exist.
# Explicit dependencies make excluded child targets reachable from the
# parent Visual Studio solution. Execute exact target paths, not guessed
# child build paths. A nonzero fixture exit fails the aggregate build.
add_custom_target(FC4PrivatePrototypeChecks
  COMMAND "$<TARGET_FILE:native_geometry_warmup_test>"
  COMMAND "$<TARGET_FILE:warp_hooks_test>"
  COMMAND "$<TARGET_FILE:warp_hooks_test>" dxgi-pixels
  COMMAND "$<TARGET_FILE:warp_frame_surface_probe_test>"
  COMMAND "$<TARGET_FILE:dunia_constants_test>"
  COMMAND "$<TARGET_FILE:d3d11_motion_decode_test>"
  COMMAND "$<TARGET_FILE:warp_constant_capture_test>"
  COMMAND "$<TARGET_FILE:d3d11_frame_test>"
  COMMAND "$<TARGET_FILE:d3d11_snapshot_test>"
  DEPENDS native_geometry_warmup_test warp_hooks_test warp_frame_surface_probe_test dunia_constants_test d3d11_motion_decode_test
          warp_constant_capture_test d3d11_frame_test d3d11_snapshot_test
  VERBATIM USES_TERMINAL)
