add_library(sb_dxc STATIC
  src/dxc.cpp
)

target_include_directories(sb_dxc PUBLIC include)
target_link_libraries(sb_dxc PUBLIC sb_common sb_config)
