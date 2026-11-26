add_library(sb_rdna STATIC
  src/rdna.cpp
)

target_include_directories(sb_rdna PUBLIC include)
target_link_libraries(sb_rdna PUBLIC sb_common)
