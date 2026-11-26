add_library(sb_uma STATIC
  src/uma.cpp
)

target_include_directories(sb_uma PUBLIC include)
target_link_libraries(sb_uma PUBLIC sb_common)
