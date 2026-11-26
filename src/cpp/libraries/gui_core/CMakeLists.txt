add_library(sb_gui_core STATIC
  src/gui.cpp
)

target_include_directories(sb_gui_core PUBLIC include)
target_link_libraries(sb_gui_core PUBLIC sb_common)
