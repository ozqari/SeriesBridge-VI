add_library(sb_storage STATIC
  src/vfs.cpp
)

target_include_directories(sb_storage PUBLIC include)
target_link_libraries(sb_storage PUBLIC sb_common)
