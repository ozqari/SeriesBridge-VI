add_library(sb_phys STATIC
  src/phys.cpp
)

target_include_directories(sb_phys PUBLIC include)
target_link_libraries(sb_phys PUBLIC sb_common)
