add_library(sb_present STATIC
  src/present.cpp
)

target_include_directories(sb_present PUBLIC include)
target_link_libraries(sb_present PUBLIC sb_common)
