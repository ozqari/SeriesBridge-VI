add_library(sb_fsr1 STATIC
  src/fsr1.cpp
)

target_include_directories(sb_fsr1 PUBLIC include)
target_link_libraries(sb_fsr1 PUBLIC sb_common)
