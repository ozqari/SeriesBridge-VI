add_library(sb_shader_cache STATIC
  src/shader_cache.cpp
)

target_include_directories(sb_shader_cache PUBLIC include)
target_link_libraries(sb_shader_cache PUBLIC sb_common)
