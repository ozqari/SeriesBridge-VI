add_library(sb_rpf STATIC
  src/rpf.cpp
)

target_include_directories(sb_rpf PUBLIC include)
target_link_libraries(sb_rpf PUBLIC sb_common)
