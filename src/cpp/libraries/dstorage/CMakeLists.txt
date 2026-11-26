add_library(sb_dstorage STATIC
  src/dstorage.cpp
)

target_include_directories(sb_dstorage PUBLIC include)
target_link_libraries(sb_dstorage PUBLIC sb_common)
