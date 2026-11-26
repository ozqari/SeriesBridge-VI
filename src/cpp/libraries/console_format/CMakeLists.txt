add_library(sb_console STATIC
  src/xbox_shader.cpp
)

target_include_directories(sb_console PUBLIC include)
target_link_libraries(sb_console PUBLIC sb_common)
