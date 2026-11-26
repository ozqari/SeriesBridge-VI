#pragma once
// Content-addressed shader store. Keys are 16 lowercase hex chars
// (demo hash; see shader_pipe). Entries are written to a temp file and
// atomically renamed; corrupt entries are discarded, never trusted.
// Blobs are capped (256 MiB) to bound memory on hostile inputs.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "sb/result.h"

namespace sb::cache {

class ShaderCache {
 public:
  static ValueOr<ShaderCache> open(std::filesystem::path root);

  ShaderCache(ShaderCache&&) = default;
  ShaderCache& operator=(ShaderCache&&) = default;
  ShaderCache(const ShaderCache&) = delete;
  ShaderCache& operator=(const ShaderCache&) = delete;

  static bool valid_key(std::string_view key);

  Status store(std::string_view key, std::span<const std::uint8_t> blob);
  // Missing entry -> Fail("cache miss"). Corrupt entry -> removed + Fail.
  ValueOr<std::vector<std::uint8_t>> load(std::string_view key) const;

  [[nodiscard]] const std::filesystem::path& root() const { return root_; }

 private:
  ShaderCache() = default;
  std::filesystem::path root_;
};

}  // namespace sb::cache
