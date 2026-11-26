// XCL-shaped report.json builder. Histograms sort descending; output goes
// through the strict sb::json writer (no NaN/inf, escaped strings).

#include "sb/report.h"

#include <algorithm>

namespace sb::report {

Builder::Builder() {
  tool_ = "sb_runtime shell (M1-M3, no guest execution)";
}

void Builder::set_tool(std::string tool) { tool_ = std::move(tool); }
void Builder::set_title(std::string title) { title_ = std::move(title); }
void Builder::set_elapsed_ms(long long ms) { elapsed_ms_ = ms; }

void Builder::add_pe(bool ok) {
  if (ok) {
    ++pe_parsed_;
  } else {
    ++pe_rejected_;
  }
}

void Builder::add_shader_ok() { ++shaders_ok_; }
void Builder::add_shader_bad() { ++shaders_bad_; }

void Builder::record_stub(const std::string& module, const std::string& function,
                          const std::string& action) {
  for (auto& e : stubs_) {
    if (e.module == module && e.function == function && e.action == action) {
      ++e.hits;
      return;
    }
  }
  stubs_.push_back(StubEntry{module, function, action, 1});
}

void Builder::record_hw_stage(unsigned pal_stage) {
  for (auto& kv : hw_stages_) {
    if (kv.first == pal_stage) {
      ++kv.second;
      return;
    }
  }
  hw_stages_.emplace_back(pal_stage, 1);
}

void Builder::record_shader_error(const std::string& err) {
  if (shader_errors_.size() < 64) {
    shader_errors_.push_back(err);
  }
}

void Builder::record_mnemonic(const std::string& mnemonic) {
  for (auto& kv : mnemonics_) {
    if (kv.first == mnemonic) {
      ++kv.second;
      return;
    }
  }
  mnemonics_.emplace_back(mnemonic, 1);
}

void Builder::set_mem_line(const std::string& line) { mem_line_ = line; }
void Builder::set_vfs_line(const std::string& line) { vfs_line_ = line; }
void Builder::set_audio_line(const std::string& line) { audio_line_ = line; }
void Builder::set_budget_line(const std::string& line) { budget_line_ = line; }
void Builder::add_note(const std::string& note) {
  if (notes_.size() < 256) {
    notes_.push_back(note);
  }
}

void Builder::set_counter(const std::string& key, std::uint64_t value) {
  for (auto& kv : counters_) {
    if (kv.first == key) {
      kv.second = value;
      return;
    }
  }
  counters_.emplace_back(key, value);
}

json::Value Builder::build() const {
  using V = json::Value;
  // called_stubs sorted by hits descending (XCL report convention).
  std::vector<StubEntry> stubs = stubs_;
  std::sort(stubs.begin(), stubs.end(),
            [](const StubEntry& a, const StubEntry& b) { return a.hits > b.hits; });
  V::Array stub_arr;
  for (const auto& s : stubs) {
    stub_arr.push_back(V::object({
        {"module", V::str(s.module)},
        {"function", V::str(s.function)},
        {"action", V::str(s.action)},
        {"hits", V::number(static_cast<double>(s.hits))},
    }));
  }
  V::Array stage_arr;
  for (const auto& kv : hw_stages_) {
    stage_arr.push_back(V::object({
        {"pal_stage", V::number(static_cast<double>(kv.first))},
        {"count", V::number(static_cast<double>(kv.second))},
    }));
  }
  std::vector<std::pair<std::string, std::uint64_t>> mn = mnemonics_;
  std::sort(mn.begin(), mn.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });
  V::Array mn_arr;
  for (const auto& kv : mn) {
    mn_arr.push_back(V::object({
        {"mnemonic", V::str(kv.first)},
        {"hits", V::number(static_cast<double>(kv.second))},
    }));
  }
  V::Array err_arr;
  for (const auto& e : shader_errors_) {
    err_arr.push_back(V::str(e));
  }
  V::Array notes;
  for (const auto& n : notes_) {
    notes.push_back(V::str(n));
  }
  V::Object shaders = {
      {"ok", V::number(static_cast<double>(shaders_ok_))},
      {"bad", V::number(static_cast<double>(shaders_bad_))},
      {"xbox_hw_stages", V::array(std::move(stage_arr))},
      {"xbox_errors", V::array(std::move(err_arr))},
      {"rdna2_mnemonics", V::array(std::move(mn_arr))},
  };
  V::Object root = {
      {"tool", V::str(tool_)},
      {"title", V::str(title_)},
      {"pe_parsed", V::number(static_cast<double>(pe_parsed_))},
      {"pe_rejected", V::number(static_cast<double>(pe_rejected_))},
      {"shaders", V::object(std::move(shaders))},
      {"called_stubs", V::array(std::move(stub_arr))},
      {"mem_smoke", V::str(mem_line_)},
      {"vfs_smoke", V::str(vfs_line_)},
      {"audio", V::str(audio_line_)},
      {"notes", V::array(std::move(notes))},
      {"elapsed_ms", V::number(static_cast<double>(elapsed_ms_))},
  };
  if (!budget_line_.empty()) {
    root.emplace_back("budget", V::str(budget_line_));
  }
  for (const auto& kv : counters_) {
    root.emplace_back(kv.first, V::number(static_cast<double>(kv.second)));
  }
  return V::object(std::move(root));
}

std::string Builder::serialize_pretty() const { return json::serialize_pretty(build()); }

}  // namespace sb::report
