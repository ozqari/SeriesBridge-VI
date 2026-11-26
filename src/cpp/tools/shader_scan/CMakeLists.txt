add_executable(shader_scan
  src/main.cpp
)

target_link_libraries(shader_scan PRIVATE sb_common sb_shader_pipe sb_shader_cache)
