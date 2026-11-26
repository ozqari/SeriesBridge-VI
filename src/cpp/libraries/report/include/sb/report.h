#pragma once
// Session report builder with the XCL report.json shape.
//
// Source: fetched public XCL docs (scratch/refs/xcl-HANDOFF.md,
// xcl-README.md): report.json carries called_stubs, shaders
// (xbox_hw_stages, xbox_errors, rdna2_instructions, undecoded dwords,
// mnemonics histogram sorted descending), d3d12 (translated pipelines,
// translation errors, uma_*), vfs, audio. SeriesBridge emits the same
// sections so future diffing against XCL stays trivial; fields this
// scaffold cannot fill yet are omitted, never fabricated.

#include <cstdint>
#include <string>
#include <vector>

#include "sb/json.h"

namespace sb::report {

class Builder {
 public:
  Builder();

  void set_tool(std::string tool);
  void set_title(std::string title);
  void set_elapsed_ms(long long ms);

  void add_pe(bool ok);
  void add_shader_ok();
  void add_shader_bad();

  // Stub/import hits, e.g. from the HLE CallLog (module + function + action).
  void record_stub(const std::string& module, const std::string& function,
                   const std::string& action);

  // Console-shader inventory: PAL hardware stage (2=ES 3=GS 4=VS 5=PS
  // 6=CS 7=MS/NGG per the XCL handoff) and structural error strings.
  void record_hw_stage(unsigned pal_stage);
  void record_shader_error(const std::string& err);

  // RDNA2 mnemonic histogram (name -> hits), emitted sorted descending.
  void record_mnemonic(const std::string& mnemonic);

  void set_mem_line(const std::string& line);
  void set_vfs_line(const std::string& line);
  void set_audio_line(const std::string& line);
  void set_budget_line(const std::string& line);
  void add_note(const std::string& note);

  void set_counter(const std::string& key, std::uint64_t value);

  [[nodiscard]] json::Value build() const;
  [[nodiscard]] std::string serialize_pretty() const;

 private:
  std::string tool_;
  std::string title_;
  long long elapsed_ms_ = 0;
  std::uint64_t pe_parsed_ = 0;
  std::uint64_t pe_rejected_ = 0;
  std::uint64_t shaders_ok_ = 0;
  std::uint64_t shaders_bad_ = 0;
  std::string mem_line_ = "not run";
  std::string vfs_line_ = "not run";
  std::string audio_line_ = "not run";
  std::string budget_line_;

  struct StubEntry {
    std::string module;
    std::string function;
    std::string action;
    std::uint64_t hits = 0;
  };
  std::vector<StubEntry> stubs_;
  std::vector<std::pair<unsigned, std::uint64_t>> hw_stages_;
  std::vector<std::string> shader_errors_;
  std::vector<std::pair<std::string, std::uint64_t>> mnemonics_;
  std::vector<std::pair<std::string, std::uint64_t>> counters_;
  std::vector<std::string> notes_;
};

}  // namespace sb::report
