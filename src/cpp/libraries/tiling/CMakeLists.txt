add_library(sb_tiling STATIC
  src/tiling.cpp
)

target_include_directories(sb_tiling PUBLIC include)
target_link_libraries(sb_tiling PUBLIC sb_common)
