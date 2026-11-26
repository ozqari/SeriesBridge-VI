add_library(sb_fence STATIC
  src/fence.cpp
)

target_include_directories(sb_fence PUBLIC include)
target_link_libraries(sb_fence PUBLIC sb_common)
