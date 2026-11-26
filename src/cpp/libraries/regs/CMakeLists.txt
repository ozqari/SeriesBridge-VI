add_library(sb_regs STATIC
  src/regs.cpp
)

target_include_directories(sb_regs PUBLIC include)
target_link_libraries(sb_regs PUBLIC sb_common)
