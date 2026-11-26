add_library(sb_report STATIC
  src/report.cpp
  src/reportx.cpp
)

target_include_directories(sb_report PUBLIC include)
target_link_libraries(sb_report PUBLIC sb_common sb_config)
