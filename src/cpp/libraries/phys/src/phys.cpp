// Physical-page math: numbers, contiguity, UMA mapping address.

#include "sb/phys.h"

namespace sb::phys {

ValueOr<std::uint64_t> page_number(std::uint64_t byte_offset) {
  if (byte_offset % kPageBytes != 0) {
    return ValueOr<std::uint64_t>::Err("offset not page aligned");
  }
  return ValueOr<std::uint64_t>::Of(byte_offset / kPageBytes);
}

ValueOr<std::uint64_t> page_offset(std::uint64_t page) {
  if (page >= (~std::uint64_t{0}) / kPageBytes) {
    return ValueOr<std::uint64_t>::Err("page number overflows");
  }
  return ValueOr<std::uint64_t>::Of(page * kPageBytes);
}

Status validate_consecutive(const std::vector<std::uint64_t>& pages) {
  if (pages.empty() || pages.size() > kMaxPagesPerMap) {
    return Status::Fail("page run empty or over cap");
  }
  for (std::size_t i = 1; i < pages.size(); ++i) {
    if (pages[i] != pages[i - 1] + 1) {
      return Status::Fail("pages must be consecutive (scattered refused)");
    }
  }
  return Status::Ok();
}

ValueOr<std::uint64_t> map_address(std::uint64_t uma_base,
                                   const std::vector<std::uint64_t>& pages) {
  if (!validate_consecutive(pages).ok()) {
    return ValueOr<std::uint64_t>::Err("non-consecutive pages");
  }
  auto off = page_offset(pages[0]);
  if (!off.ok()) {
    return ValueOr<std::uint64_t>::Err(off.status().message());
  }
  if (uma_base > ~std::uint64_t{0} - off.value()) {
    return ValueOr<std::uint64_t>::Err("UMA address overflows");
  }
  return ValueOr<std::uint64_t>::Of(uma_base + off.value());
}

}  // namespace sb::phys
