add_library(sb_dxbc STATIC
  src/dxbc.cpp
)

target_include_directories(sb_dxbc PUBLIC include)
target_link_libraries(sb_dxbc PUBLIC sb_common)
