add_library(sb_config STATIC
  src/json.cpp
  src/config.cpp
)

target_include_directories(sb_config PUBLIC include)
target_link_libraries(sb_config PUBLIC sb_common)
