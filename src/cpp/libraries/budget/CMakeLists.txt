add_library(sb_budget STATIC
  src/budget.cpp
)

target_include_directories(sb_budget PUBLIC include)
target_link_libraries(sb_budget PUBLIC sb_common)
