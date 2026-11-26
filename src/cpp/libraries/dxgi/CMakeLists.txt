add_library(sb_dxgi STATIC
  src/dxgi_budget.cpp
)

target_include_directories(sb_dxgi PUBLIC include)
target_link_libraries(sb_dxgi PUBLIC sb_common sb_budget)
