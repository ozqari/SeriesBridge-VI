add_library(sb_guest_memory STATIC
  src/guest_memory.cpp
)

target_include_directories(sb_guest_memory PUBLIC include)
target_link_libraries(sb_guest_memory PUBLIC sb_common)

# std::mutex needs pthread on some toolchains; MSVC links it implicitly.
find_package(Threads)
if(TARGET Threads::Threads)
  target_link_libraries(sb_guest_memory PUBLIC Threads::Threads)
endif()
