// Unit tests: XCL-shaped report builder — counters, stub histogram order,
// mnemonic histogram order, stage inventory, pretty JSON.

#include <cstdio>
#include <string>

#include "sb/report.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  sb::report::Builder b;
  b.set_title("D:\\game");
  b.set_elapsed_ms(12);
  b.add_pe(true);
  b.add_pe(false);
  b.add_shader_ok();
  b.add_shader_bad();
  b.record_stub("xaudio2_9.dll", "XAudio2Create", "system");
  b.record_stub("kernelx.dll", "MapTitlePhysicalPages", "stub");
  b.record_stub("kernelx.dll", "MapTitlePhysicalPages", "stub");
  b.record_hw_stage(5);
  b.record_hw_stage(4);
  b.record_shader_error("xbch payload truncated");
  b.record_mnemonic("v_add_f32");
  b.record_mnemonic("v_add_f32");
  b.record_mnemonic("s_barrier");
  b.set_mem_line("pass");
  b.set_vfs_line("pass");
  b.set_budget_line("ok usage=1GiB budget=8GiB");
  b.set_counter("translated_pipelines", 3);
  b.add_note("synthetic fixture");

  const std::string json = b.serialize_pretty();
  // Stub histogram: the 2-hit stub sorts before the 1-hit one.
  const auto stub_pos = json.find("MapTitlePhysicalPages");
  const auto sys_pos = json.find("XAudio2Create");
  CHECK(stub_pos != std::string::npos && sys_pos != std::string::npos);
  CHECK(stub_pos < sys_pos);
  // Mnemonic histogram likewise.
  const auto add_pos = json.find("v_add_f32");
  const auto bar_pos = json.find("s_barrier");
  CHECK(add_pos != std::string::npos && bar_pos != std::string::npos);
  CHECK(add_pos < bar_pos);
  CHECK(json.find("pe_parsed") != std::string::npos);
  CHECK(json.find("xbox_hw_stages") != std::string::npos);
  CHECK(json.find("translated_pipelines") != std::string::npos);
  CHECK(json.find("synthetic fixture") != std::string::npos);

  std::printf("test_report: PASS\n");
  return 0;
}
