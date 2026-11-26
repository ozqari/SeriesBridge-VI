add_library(sb_blanes STATIC
  src/blanes.cpp
)

target_include_directories(sb_blanes PUBLIC include)
target_link_libraries(sb_blanes PUBLIC sb_common)
