// BCPack front door: mode table + request validation.

#include "sb/bcpack.h"

namespace sb::bcpack {

std::optional<std::size_t> block_size(std::uint8_t mode) {
  switch (mode) {
    case 1:
    case 4:
      return 8;
    case 3:
    case 5:
    case 6:
    case 7:
      return 16;
    default:
      return std::nullopt;
  }
}

bool can_decode(std::uint8_t mode) { return block_size(mode).has_value(); }

const char* kind_string(ErrorKind kind) {
  switch (kind) {
    case ErrorKind::Unsupported: return "unsupported";
    case ErrorKind::OutputSize: return "output size";
    case ErrorKind::Decode: return "decode";
    case ErrorKind::None: return "ok";
  }
  return "ok";
}

Status validate_decode(std::uint8_t mode, std::size_t out_len) {
  const auto block = block_size(mode);
  if (!block.has_value()) {
    return Status::Fail("no decoder for this mode");
  }
  if (out_len == 0 || out_len % block.value() != 0) {
    return Status::Fail("the output size is not a whole number of blocks");
  }
  return Status::Ok();
}

}  // namespace sb::bcpack
