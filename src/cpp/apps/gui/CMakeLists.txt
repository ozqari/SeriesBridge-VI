# Qt 6 Widgets launcher shell. Built only with -DSERIESBRIDGE_WITH_QT=ON
# (off by default: CI and this workspace build the portable core + tests).
# Requires Qt6 Widgets (e.g. winget install KDE.Qt6, then
# cmake -S src/cpp -B build/qt -G Ninja -DSERIESBRIDGE_WITH_QT=ON).
find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(CMAKE_AUTOMOC ON)

add_executable(sb_gui
  src/main.cpp
  src/MainWindow.cpp
)

target_include_directories(sb_gui PRIVATE src)
target_link_libraries(sb_gui PRIVATE sb_gui_core sb_title sb_hle Qt6::Widgets)

if(MSVC)
  target_compile_options(sb_gui PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
