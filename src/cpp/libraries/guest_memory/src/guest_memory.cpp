// Lazy guest page-space implementation. Committed pages are zero-filled on
// first touch; aliases are resolved on every access so two views always
// observe the same backing bytes.

#include "sb/guest_memory.h"

#include <limits>
#include <utility>

#include "sb/span_reader.h"

namespace sb::guest {

namespace {
constexpr std::uint64_t kMaxSize = 64ull << 30;  // 64 GiB sanity cap

bool add_overflows(std::uint64_t a, std::uint64_t b) {
  return b > (std::numeric_limits<std::uint64_t>::max)() - a;
}
}  // namespace

GuestMemory::GuestMemory(GuestMemory&& other) noexcept
    : size_(other.size_),
      page_size_(other.page_size_),
      pages_(std::move(other.pages_)),
      aliases_(std::move(other.aliases_)),
      bytes_written_(other.bytes_written_),
      bytes_read_(other.bytes_read_) {
  // `other` keeps its own fresh mutex and is left holding no pages.
  other.size_ = 0;
  other.bytes_written_ = 0;
  other.bytes_read_ = 0;
}

ValueOr<GuestMemory> GuestMemory::create(Config cfg) {
  if (cfg.page_size != 4096 && cfg.page_size != 65536) {
    return ValueOr<GuestMemory>::Err("page_size must be 4096 or 65536");
  }
  if (cfg.size == 0 || cfg.size > kMaxSize || cfg.size % cfg.page_size != 0) {
    return ValueOr<GuestMemory>::Err("size must be a nonzero page multiple (<= 64 GiB)");
  }
  GuestMemory m;
  m.size_ = cfg.size;
  m.page_size_ = cfg.page_size;
  return ValueOr<GuestMemory>::Of(std::move(m));
}

bool GuestMemory::in_range(std::uint64_t base, std::uint64_t size) const {
  if (size == 0 || add_overflows(base, size)) {
    return false;
  }
  return base + size <= size_;
}

bool GuestMemory::resolve(std::uint64_t addr, std::uint64_t& page_idx,
                          std::uint32_t& page_off) const {
  if (addr >= size_) {
    return false;
  }
  std::uint64_t phys = addr;
  for (const auto& a : aliases_) {
    if (add_overflows(a.view_base, a.size)) {
      continue;
    }
    if (addr >= a.view_base && addr < a.view_base + a.size) {
      const std::uint64_t off = addr - a.view_base;
      if (add_overflows(a.src_base, off)) {
        return false;
      }
      phys = a.src_base + off;
      break;
    }
  }
  if (phys >= size_) {
    return false;
  }
  page_idx = phys / page_size_;
  page_off = static_cast<std::uint32_t>(phys % page_size_);
  return true;
}

Status GuestMemory::commit(std::uint64_t base, std::uint64_t size) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!in_range(base, size)) {
    return Status::Fail("commit: range out of bounds");
  }
  const std::uint64_t first = base / page_size_;
  const std::uint64_t last = (base + size - 1) / page_size_;
  for (std::uint64_t p = first; p <= last; ++p) {
    auto it = pages_.find(p);
    if (it == pages_.end()) {
      pages_.emplace(p, std::vector<std::uint8_t>(page_size_, 0));
    }
  }
  return Status::Ok();
}

Status GuestMemory::write(std::uint64_t base, std::span<const std::uint8_t> data) {
  if (data.empty()) {
    return Status::Ok();
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (!in_range(base, data.size())) {
    return Status::Fail("write: range out of bounds");
  }
  std::size_t done = 0;
  while (done < data.size()) {
    std::uint64_t page_idx = 0;
    std::uint32_t page_off = 0;
    if (!resolve(base + done, page_idx, page_off)) {
      return Status::Fail("write: address maps outside guest space");
    }
    auto it = pages_.find(page_idx);
    if (it == pages_.end()) {
      it = pages_.emplace(page_idx, std::vector<std::uint8_t>(page_size_, 0)).first;
    }
    const std::size_t room = page_size_ - page_off;
    const std::size_t want = data.size() - done;
    const std::size_t n = room < want ? room : want;
    for (std::size_t i = 0; i < n; ++i) {
      it->second[page_off + i] = data[done + i];
    }
    done += n;
  }
  bytes_written_ += data.size();
  return Status::Ok();
}

ValueOr<std::vector<std::uint8_t>> GuestMemory::read(std::uint64_t base,
                                                    std::size_t len) const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (len == 0) {
    return ValueOr<std::vector<std::uint8_t>>::Of(std::vector<std::uint8_t>{});
  }
  if (!in_range(base, len)) {
    return ValueOr<std::vector<std::uint8_t>>::Err("read: range out of bounds");
  }
  std::vector<std::uint8_t> out;
  out.reserve(len);
  std::size_t done = 0;
  while (done < len) {
    std::uint64_t page_idx = 0;
    std::uint32_t page_off = 0;
    if (!resolve(base + done, page_idx, page_off)) {
      return ValueOr<std::vector<std::uint8_t>>::Err("read: address maps outside guest space");
    }
    const auto it = pages_.find(page_idx);
    if (it == pages_.end()) {
      return ValueOr<std::vector<std::uint8_t>>::Err("read: page not committed (guest fault)");
    }
    const std::size_t room = page_size_ - page_off;
    const std::size_t want = len - done;
    const std::size_t n = room < want ? room : want;
    out.insert(out.end(), it->second.begin() + page_off, it->second.begin() + page_off + n);
    done += n;
  }
  bytes_read_ += len;
  return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
}

Status GuestMemory::alias(std::uint64_t view_base, std::uint64_t src_base, std::uint64_t size) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!in_range(view_base, size) || !in_range(src_base, size)) {
    return Status::Fail("alias: range out of bounds");
  }
  // Views must not overlap committed pages (they are a second mapping, and
  // overlapping a live mapping would hide it); src must be committed or be
  // committed later -- reads fault until backing exists, which is by design.
  const std::uint64_t v_first = view_base / page_size_;
  const std::uint64_t v_last = (view_base + size - 1) / page_size_;
  for (std::uint64_t p = v_first; p <= v_last; ++p) {
    if (pages_.find(p) != pages_.end()) {
      return Status::Fail("alias: view overlaps a committed page");
    }
  }
  for (const auto& a : aliases_) {
    const std::uint64_t a_end = a.view_base + a.size;
    const std::uint64_t v_end = view_base + size;
    if (view_base < a_end && a.view_base < v_end) {
      return Status::Fail("alias: view overlaps an existing alias");
    }
  }
  aliases_.push_back(Alias{view_base, src_base, size});
  return Status::Ok();
}

Status GuestMemory::decommit(std::uint64_t base, std::uint64_t size) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!in_range(base, size)) {
    return Status::Fail("decommit: range out of bounds");
  }
  const std::uint64_t first = base / page_size_;
  const std::uint64_t last = (base + size - 1) / page_size_;
  for (std::uint64_t p = first; p <= last; ++p) {
    pages_.erase(p);
  }
  const std::uint64_t end = base + size;
  for (auto it = aliases_.begin(); it != aliases_.end();) {
    const std::uint64_t a_end = it->view_base + it->size;
    if (base < a_end && it->view_base < end) {
      it = aliases_.erase(it);
    } else {
      ++it;
    }
  }
  return Status::Ok();
}

Stats GuestMemory::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  Stats s;
  s.pages = pages_.size();
  s.committed_bytes = pages_.size() * page_size_;
  s.aliases = aliases_.size();
  s.bytes_written = bytes_written_;
  s.bytes_read = bytes_read_;
  return s;
}

}  // namespace sb::guest
