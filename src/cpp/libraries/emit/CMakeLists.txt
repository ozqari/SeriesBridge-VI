add_library(sb_emit STATIC
  src/emit.cpp
)

target_include_directories(sb_emit PUBLIC include)
target_link_libraries(sb_emit PUBLIC sb_common)
