add_library(sb_texdesc STATIC
  src/texdesc.cpp
)

target_include_directories(sb_texdesc PUBLIC include)
target_link_libraries(sb_texdesc PUBLIC sb_common)
