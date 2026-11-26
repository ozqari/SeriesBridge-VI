add_library(sb_pe STATIC
  src/pe.cpp
)

target_include_directories(sb_pe PUBLIC include)
target_link_libraries(sb_pe PUBLIC sb_common)
