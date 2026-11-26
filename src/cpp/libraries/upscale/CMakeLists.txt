add_library(sb_upscale STATIC
  src/upscale.cpp
)

target_include_directories(sb_upscale PUBLIC include)
target_link_libraries(sb_upscale PUBLIC sb_common)
