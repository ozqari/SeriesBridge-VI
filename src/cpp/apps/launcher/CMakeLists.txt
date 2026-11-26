add_executable(sb_launcher
  src/main.cpp
)

target_link_libraries(sb_launcher PRIVATE sb_common sb_pe sb_config sb_storage)
