add_library(sb_ipc STATIC
  src/ipc.cpp
)

target_include_directories(sb_ipc PUBLIC include)
target_link_libraries(sb_ipc PUBLIC sb_common)

if(WIN32)
  target_sources(sb_ipc PRIVATE src/ipc_win32.cpp)
endif()
