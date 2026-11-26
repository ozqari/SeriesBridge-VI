#pragma once
// Checked read-only PE parser for inspection tooling (M2).
// Validates DOS magic, NT headers, section table (counts, bounds, raw-data
// overlap) and the import directory, then reports machine type, sections,
// and imported DLL names. Rejects malformed input with a reason; never
// maps or executes anything.

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::pe {

struct SectionInfo {
  std::string name;
  std::uint32_t virtual_size = 0;
  std::uint32_t virtual_address = 0;
  std::uint32_t raw_size = 0;
  std::uint32_t raw_ptr = 0;
};

struct PeSummary {
  bool is_64_bit = false;
  std::uint16_t machine = 0;
  std::string machine_name;
  std::uint16_t num_sections = 0;
  std::vector<SectionInfo> sections;
  std::vector<std::string> import_dlls;
  std::vector<std::string> warnings;
};

ValueOr<PeSummary> parse(std::span<const std::uint8_t> bytes);

}  // namespace sb::pe
