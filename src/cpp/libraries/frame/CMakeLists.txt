add_library(sb_frame STATIC
  src/frame.cpp
)

target_include_directories(sb_frame PUBLIC include)
target_link_libraries(sb_frame PUBLIC sb_common)
