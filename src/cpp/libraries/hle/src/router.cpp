// Import router: case-insensitive data-driven routing plus a hit log.
// A Stub outcome must always surface as a logged safe failure at the call
// site; this table only classifies.

#include "sb/router.h"

#include <cctype>

namespace sb::hle {

namespace {

std::string lower(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

bool ieq(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

}  // namespace

const char* to_string(Action action) {
  switch (action) {
    case Action::Hle:
      return "hle";
    case Action::System:
      return "system";
    case Action::Stub:
      return "stub";
    case Action::Unsupported:
      return "unsupported";
  }
  return "unknown";
}

void Router::add(Route route) {
  route.module = lower(std::move(route.module));
  routes_.push_back(std::move(route));
}

Action Router::route(const std::string& module, const std::string& function,
                     const std::string** note_out) const {
  const std::string mod = lower(module);
  const Route* module_default = nullptr;
  for (const auto& r : routes_) {
    if (r.module != "*" && r.module != mod) {
      continue;
    }
    if (r.function.empty()) {
      if (r.module != "*" && !module_default) {
        module_default = &r;
      }
      continue;
    }
    if (ieq(r.function, function)) {
      if (note_out) {
        *note_out = &r.note;
      }
      return r.action;
    }
  }
  if (module_default) {
    if (note_out) {
      *note_out = &module_default->note;
    }
    return module_default->action;
  }
  // A "*" catch-all with empty function is a deliberate policy choice;
  // anything else is Unsupported by default (loud failure, never silent ok).
  for (const auto& r : routes_) {
    if (r.module == "*" && r.function.empty()) {
      if (note_out) {
        *note_out = &r.note;
      }
      return r.action;
    }
  }
  return Action::Unsupported;
}

Router Router::with_xcl_observed_table() {
  Router r;
  const char* prov = "attested in public XCL README/HANDOFF (fetched 2026-11-26); SB: planned";
  // Kernel/memory placeholders observed during retail bring-up.
  r.add({"kernelx.dll", "VirtualAlloc", Action::Stub, prov});
  r.add({"kernelx.dll", "XMemMapPhysicalPages", Action::Stub, prov});
  r.add({"kernelx.dll", "XMemMapPhysicalPagesScatter", Action::Stub, prov});
  r.add({"kernelx.dll", "Wait32BitValueX", Action::Stub, prov});
  r.add({"kernelx.dll", "Wait64BitValueX", Action::Stub, prov});
  // Console D3D12.X entry points named in the handoff.
  r.add({"d3d12_xs.dll", "ExecuteCommandListsX", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "PresentX", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "SetFrameIntervalX", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "WaitFrameEventX", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "GetResourceAllocationInfo", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "CreateShaderResourceView", Action::Stub, prov});
  r.add({"d3d12_xs.dll", "Write64BitValueBottomOfPipeX", Action::Stub, prov});
  // Game-owned DLLs run natively upstream (README: Bink2, XboxBvhBuilder, FSR4).
  r.add({"bink2w64.dll", "", Action::Hle, "game-owned Bink2 decoder runs natively (XCL README); SB: planned"});
  r.add({"xboxbvhbuilder.dll", "", Action::Hle,
         "game-owned BVH builder runs on PC GPU (XCL README); SB: planned"});
  r.add({"amd_fidelityfx_upscaler_xbox.dll", "", Action::Hle,
         "game-owned FSR4 DLL replayed on GPU (XCL README); SB: design only"});
  r.add({"msopusdecoder.dll", "", Action::System,
         "Opus 0x704F via system MSOpusDecoder (XCL README); SB: planned"});
  return r;
}

void CallLog::record(const std::string& module, const std::string& function, Action action) {
  for (auto& e : entries_) {
    if (ieq(e.module, module) && ieq(e.function, function) && e.action == action) {
      ++e.hits;
      return;
    }
  }
  entries_.push_back(Entry{module, function, action, 1});
}

std::uint64_t CallLog::total() const {
  std::uint64_t n = 0;
  for (const auto& e : entries_) {
    n += e.hits;
  }
  return n;
}

}  // namespace sb::hle
