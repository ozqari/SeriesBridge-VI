foreach(t test_span_reader test_pe test_guest_memory test_ipc test_shader_pipe
          test_json test_config test_vfs test_router test_xbox_shader test_budget
          test_dxgi test_present test_report test_upscale
          test_fsr1 test_rdna test_texdesc test_uma test_dxc
          test_dxbc test_gamesave test_tiling test_phys test_stubdb
          test_swizzle test_rpf test_presentx test_emit test_bcpack
          test_reportx test_dstorage test_frame test_fence test_regs test_bdd
          test_xma test_upper test_blanes test_title test_gui)
  add_executable(${t} ${t}.cpp)
  target_link_libraries(${t} PRIVATE
    sb_common sb_ipc sb_pe sb_guest_memory sb_shader_pipe sb_shader_cache
    sb_config sb_storage sb_hle sb_console sb_budget sb_dxgi sb_present
    sb_report sb_upscale sb_fsr1 sb_rdna sb_texdesc sb_uma sb_dxc sb_dxbc
    sb_gamesave sb_tiling sb_phys sb_stubdb sb_swizzle sb_rpf sb_presentx
    sb_emit sb_bcpack sb_dstorage sb_frame sb_fence sb_regs sb_bdd sb_xma
    sb_upper sb_blanes sb_title sb_gui_core)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
