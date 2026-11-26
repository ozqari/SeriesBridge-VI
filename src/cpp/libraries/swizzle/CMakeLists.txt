add_library(sb_swizzle STATIC
  src/swizzle.cpp
  src/swizzle_tables.cpp
)

target_include_directories(sb_swizzle PUBLIC include)
target_link_libraries(sb_swizzle PUBLIC sb_common sb_tiling)
