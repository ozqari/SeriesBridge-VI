add_library(sb_presentx STATIC
  src/presentx.cpp
)

target_include_directories(sb_presentx PUBLIC include)
target_link_libraries(sb_presentx PUBLIC sb_common)
