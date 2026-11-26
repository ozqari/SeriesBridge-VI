// Atomic content-addressed store: temp file + rename; validate on read.

#include "sb/shader_cache.h"

#include <cstdio>
#include <fstream>

#include "sb/span_reader.h"

namespace sb::cache {

namespace {
constexpr std::size_t kMaxBlob = 256u * 1024u * 1024u;
}

bool ShaderCache::valid_key(std::string_view key) {
  if (key.size() != 16) {
    return false;
  }
  for (char c : key) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return false;
    }
  }
  return true;
}

ValueOr<ShaderCache> ShaderCache::open(std::filesystem::path root) {
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  if (ec || !std::filesystem::is_directory(root, ec) || ec) {
    return ValueOr<ShaderCache>::Err("cache root is not a writable directory");
  }
  ShaderCache c;
  c.root_ = std::move(root);
  return ValueOr<ShaderCache>::Of(std::move(c));
}

Status ShaderCache::store(std::string_view key, std::span<const std::uint8_t> blob) {
  if (!valid_key(key)) {
    return Status::Fail("store: invalid key (want 16 lowercase hex chars)");
  }
  if (blob.size() > kMaxBlob) {
    return Status::Fail("store: blob exceeds 256 MiB cap");
  }
  const std::filesystem::path final_path = root_ / std::string(key);
  const std::filesystem::path tmp_path = root_ / (std::string(key) + ".tmp");
  {
    std::ofstream f(tmp_path, std::ios::binary | std::ios::trunc);
    if (!f) {
      return Status::Fail("store: cannot open temp file");
    }
    f.write(reinterpret_cast<const char*>(blob.data()),
            static_cast<std::streamsize>(blob.size()));
    f.flush();
    if (!f) {
      std::error_code ec;
      std::filesystem::remove(tmp_path, ec);
      return Status::Fail("store: failed writing temp file");
    }
  }
  std::error_code ec;
  // If a valid entry already exists with identical content, keep it (free no-op).
  if (std::filesystem::exists(final_path, ec) && !ec) {
    std::error_code sec;
    const auto have = std::filesystem::file_size(final_path, sec);
    if (!sec && have == blob.size()) {
      std::ifstream f(final_path, std::ios::binary);
      std::vector<std::uint8_t> cur(blob.size());
      if (f && f.read(reinterpret_cast<char*>(cur.data()),
                      static_cast<std::streamsize>(cur.size())) &&
          cur == std::vector<std::uint8_t>(blob.begin(), blob.end())) {
        std::filesystem::remove(tmp_path, ec);
        return Status::Ok();
      }
    }
  }
  std::filesystem::rename(tmp_path, final_path, ec);
  if (ec) {
    std::filesystem::remove(tmp_path, ec);
    return Status::Fail("store: atomic rename failed");
  }
  return Status::Ok();
}

ValueOr<std::vector<std::uint8_t>> ShaderCache::load(std::string_view key) const {
  if (!valid_key(key)) {
    return ValueOr<std::vector<std::uint8_t>>::Err("load: invalid key");
  }
  const std::filesystem::path p = root_ / std::string(key);
  std::error_code ec;
  if (!std::filesystem::exists(p, ec) || ec) {
    return ValueOr<std::vector<std::uint8_t>>::Err("cache miss");
  }
  const auto size = std::filesystem::file_size(p, ec);
  if (ec || size > kMaxBlob) {
    std::filesystem::remove(p, ec);
    return ValueOr<std::vector<std::uint8_t>>::Err("corrupt entry discarded");
  }
  std::ifstream f(p, std::ios::binary);
  if (!f) {
    return ValueOr<std::vector<std::uint8_t>>::Err("cache miss");
  }
  std::vector<std::uint8_t> out(static_cast<std::size_t>(size));
  if (!out.empty() &&
      !f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()))) {
    std::filesystem::remove(p, ec);
    return ValueOr<std::vector<std::uint8_t>>::Err("corrupt entry discarded");
  }
  return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
}

}  // namespace sb::cache
