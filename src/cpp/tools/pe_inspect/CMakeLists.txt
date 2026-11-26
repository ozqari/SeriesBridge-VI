add_executable(pe_inspect
  src/main.cpp
)

target_link_libraries(pe_inspect PRIVATE sb_common sb_pe)
