#pragma once
// Guest memory model (M3): a lazy guest-physical page space independent of
// host pointers and D3D12 resources. Pages commit on first use (or explicit
// commit); aliases let two guest views share one backing page; accounting
// tracks committed bytes, pages, aliases, and transfer volume.
// Thread-safe. No GPU backing yet -- host strategy lands with the D3D12 work.

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

#include "sb/result.h"

namespace sb::guest {

struct Config {
  std::uint64_t size = 16ull << 30;  // 16 GiB logical space
  std::uint32_t page_size = 4096;    // 4096 or 65536
};

struct Stats {
  std::uint64_t committed_bytes = 0;
  std::uint64_t pages = 0;
  std::uint64_t aliases = 0;
  std::uint64_t bytes_written = 0;
  std::uint64_t bytes_read = 0;
};

class GuestMemory {
 public:
  static ValueOr<GuestMemory> create(Config cfg);

  GuestMemory(GuestMemory&& other) noexcept;  // moves pages; source left valid-but-empty
  GuestMemory& operator=(GuestMemory&&) = delete;  // moves are one-way (out of factories)
  GuestMemory(const GuestMemory&) = delete;
  GuestMemory& operator=(const GuestMemory&) = delete;

  // Zero-fill-commit a range (rounded out to page boundaries).
  Status commit(std::uint64_t base, std::uint64_t size);
  // Write commits every touched page first (copy-on-first-touch).
  Status write(std::uint64_t base, std::span<const std::uint8_t> data);
  // Reads fail on uncommitted pages (guest would fault; never synthesize).
  // Reads/writes through alias views land on the backing page.
  ValueOr<std::vector<std::uint8_t>> read(std::uint64_t base, std::size_t len) const;
  // Map [view_base, view_base+size) onto [src_base, src_base+size).
  Status alias(std::uint64_t view_base, std::uint64_t src_base, std::uint64_t size);
  Status decommit(std::uint64_t base, std::uint64_t size);

  [[nodiscard]] Stats stats() const;
  [[nodiscard]] std::uint64_t size() const { return size_; }
  [[nodiscard]] std::uint32_t page_size() const { return page_size_; }

 private:
  GuestMemory() = default;
  struct Alias {
    std::uint64_t view_base = 0;
    std::uint64_t src_base = 0;
    std::uint64_t size = 0;
  };
  [[nodiscard]] bool in_range(std::uint64_t base, std::uint64_t size) const;
  // Resolve a guest address to its backing page index + page offset.
  // Returns false for unmapped addresses (no page, no alias).
  [[nodiscard]] bool resolve(std::uint64_t addr, std::uint64_t& page_idx,
                            std::uint32_t& page_off) const;

  std::uint64_t size_ = 0;
  std::uint32_t page_size_ = 4096;
  mutable std::mutex mutex_;
  std::unordered_map<std::uint64_t, std::vector<std::uint8_t>> pages_;
  std::vector<Alias> aliases_;
  std::uint64_t bytes_written_ = 0;
  std::uint64_t bytes_read_ = 0;
};

}  // namespace sb::guest
