add_library(sb_hle STATIC
  src/router.cpp
)

target_include_directories(sb_hle PUBLIC include)
target_link_libraries(sb_hle PUBLIC sb_common)
