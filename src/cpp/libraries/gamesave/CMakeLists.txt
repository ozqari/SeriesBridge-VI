add_library(sb_gamesave STATIC
  src/gamesave.cpp
)

target_include_directories(sb_gamesave PUBLIC include)
target_link_libraries(sb_gamesave PUBLIC sb_common)
