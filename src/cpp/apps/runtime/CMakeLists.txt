add_executable(sb_runtime
  src/main.cpp
)

target_link_libraries(sb_runtime PRIVATE
  sb_common sb_pe sb_guest_memory sb_shader_pipe sb_shader_cache sb_config sb_storage
  sb_budget sb_dxgi sb_present sb_report sb_upscale)
