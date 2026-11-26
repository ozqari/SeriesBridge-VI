// DXC policy: version math, candidate ordering, -O0 threshold, cache key.

#include "sb/dxc.h"

#include <cctype>

namespace sb::dxc {

ValueOr<Version> parse_version(const std::string& text) {
  Version v{0, 0, 0, 0};
  std::size_t pos = 0;
  for (int i = 0; i < 4; ++i) {
    if (pos >= text.size()) {
      break;
    }
    std::size_t end = pos;
    while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) {
      ++end;
    }
    if (end == pos || end - pos > 10) {
      return ValueOr<Version>::Err("bad version number");
    }
    unsigned long n = 0;
    for (std::size_t k = pos; k < end; ++k) {
      n = n * 10u + static_cast<unsigned long>(text[k] - '0');
      if (n > 0xFFFFFFFFul) {
        return ValueOr<Version>::Err("version part overflows");
      }
    }
    v[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(n);
    pos = end;
    if (pos < text.size()) {
      if (text[pos] != '.') {
        return ValueOr<Version>::Err("bad version separator");
      }
      ++pos;
      if (i == 3 && pos != text.size()) {
        return ValueOr<Version>::Err("trailing version text");
      }
    }
  }
  if (pos != text.size()) {
    return ValueOr<Version>::Err("trailing version text");
  }
  return ValueOr<Version>::Of(v);
}

bool is_dxc_release(const Version& file_version) {
  return file_version[0] >= 1 && file_version[0] <= 9;
}

LibraryVersion library_version(const Version* file_version_or_null, std::uint32_t info_major,
                               std::uint32_t info_minor) {
  if (file_version_or_null != nullptr && is_dxc_release(*file_version_or_null)) {
    return LibraryVersion{true, (*file_version_or_null)[0], (*file_version_or_null)[1]};
  }
  if (info_major != 0 || info_minor != 0) {
    return LibraryVersion{true, info_major, info_minor};
  }
  return LibraryVersion{false, 0, 0};
}

bool outdated(const LibraryVersion& v) {
  if (!v.has) {
    return false;  // unknown: do not claim either way
  }
  return v.major < kRecommendedMajor ||
         (v.major == kRecommendedMajor && v.minor < kRecommendedMinor);
}

std::vector<std::string> order_candidates(
    const std::vector<std::pair<std::string, bool>>& has_release) {
  // Portable stand-in for XCL's (dxc_release, sdk version, name) ordering:
  // release folders first (stable), then others, each alphabetical.
  std::vector<std::string> releases, others;
  for (const auto& [label, is_release] : has_release) {
    (is_release ? releases : others).push_back(label);
  }
  std::vector<std::string> out;
  out.insert(out.end(), releases.begin(), releases.end());
  out.insert(out.end(), others.begin(), others.end());
  return out;
}

CompileArgs compile_args(const std::string& profile, std::size_t hlsl_bytes) {
  CompileArgs args;
  args.profile = profile;
  args.optimize_none = hlsl_bytes > kO0ThresholdBytes;
  return args;
}

std::string cache_key(const std::string& source, const std::string& translator,
                      const std::string& dxc_version, const std::string& profile) {
  constexpr std::uint64_t kOffset = 14695981039346656037ull;
  constexpr std::uint64_t kPrime = 1099511628211ull;
  std::uint64_t h = kOffset;
  auto mix = [&](const std::string& s) {
    for (unsigned char c : s) {
      h ^= c;
      h *= kPrime;
    }
    h ^= 0xFFu;
    h *= kPrime;
  };
  mix(source);
  mix(translator);
  mix(dxc_version);
  mix(profile);
  char hex[17] = {};
  constexpr char kDigits[] = "0123456789abcdef";
  for (int i = 15; i >= 0; --i) {
    hex[i] = kDigits[h & 0xFu];
    h >>= 4u;
  }
  return std::string(hex, 16);
}

}  // namespace sb::dxc
