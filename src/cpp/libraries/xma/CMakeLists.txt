add_library(sb_xma STATIC
  src/xma.cpp
)

target_include_directories(sb_xma PUBLIC include)
target_link_libraries(sb_xma PUBLIC sb_common)
