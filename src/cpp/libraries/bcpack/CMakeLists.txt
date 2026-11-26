add_library(sb_bcpack STATIC
  src/bcpack.cpp
)

target_include_directories(sb_bcpack PUBLIC include)
target_link_libraries(sb_bcpack PUBLIC sb_common)
