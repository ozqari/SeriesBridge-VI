add_library(sb_upper STATIC
  src/upper.cpp
)

target_include_directories(sb_upper PUBLIC include)
target_link_libraries(sb_upper PUBLIC sb_common)
