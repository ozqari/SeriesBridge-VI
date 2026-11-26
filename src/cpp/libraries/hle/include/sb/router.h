#pragma once
// Data-driven import router (M6 foundation).
//
// Every imported function resolves to exactly one outcome:
//   Hle         - implemented by a project-owned compatibility module
//   System      - forwarded to a same-named Windows API (explicit allow-list)
//   Stub        - logged and answered with a safe failure, never silent success
//   Unsupported - no route; the load fails loudly with the missing name
//
// Module-default entries (empty function) apply to all imports of a module,
// e.g. game-owned DLLs that run natively. seed_xcl_observed() installs the
// startup table built ONLY from API names attested in the fetched public
// XCL docs (README/HANDOFF); each entry records that provenance. Anything
// else must come from measured title telemetry, never invention.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "sb/result.h"

namespace sb::hle {

enum class Action { Hle, System, Stub, Unsupported };

[[nodiscard]] const char* to_string(Action action);

struct Route {
  std::string module;    // lowercase "name.dll", or "*" for any module
  std::string function;  // exact name, or "" for module default
  Action action = Action::Unsupported;
  std::string note;  // provenance: who observed it, SB milestone
};

class Router {
 public:
  void add(Route route);
  // Case-insensitive module match; exact function match, else module default,
  // else Unsupported. Never throws.
  [[nodiscard]] Action route(const std::string& module, const std::string& function,
                             const std::string** note_out = nullptr) const;

  // Startup table from public XCL documentation (see notes on each entry).
  static Router with_xcl_observed_table();

 private:
  std::vector<Route> routes_;
};

// Counts stub/unsupported hits per import for report.json. Thread-compatible
// with external locking; the runtime uses one per process.
class CallLog {
 public:
  void record(const std::string& module, const std::string& function, Action action);
  struct Entry {
    std::string module;
    std::string function;
    Action action;
    std::uint64_t hits = 0;
  };
  [[nodiscard]] std::vector<Entry> entries() const { return entries_; }
  [[nodiscard]] std::uint64_t total() const;

 private:
  std::vector<Entry> entries_;
};

}  // namespace sb::hle
