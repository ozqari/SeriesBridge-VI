add_library(sb_bdd STATIC
  src/bdd.cpp
)

target_include_directories(sb_bdd PUBLIC include)
target_link_libraries(sb_bdd PUBLIC sb_common)
