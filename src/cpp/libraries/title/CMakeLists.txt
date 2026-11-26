add_library(sb_title STATIC
  src/title.cpp
)

target_include_directories(sb_title PUBLIC include)
target_link_libraries(sb_title PUBLIC sb_common)
