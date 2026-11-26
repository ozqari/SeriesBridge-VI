add_library(sb_stubdb STATIC
  src/stubdb.cpp
)

target_include_directories(sb_stubdb PUBLIC include)
target_link_libraries(sb_stubdb PUBLIC sb_common)
