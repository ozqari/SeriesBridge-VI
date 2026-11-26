add_library(sb_shader_pipe STATIC
  src/shader_pipe.cpp
)

target_include_directories(sb_shader_pipe PUBLIC include)
target_link_libraries(sb_shader_pipe PUBLIC sb_common)
