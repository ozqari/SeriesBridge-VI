// XGameSave path math. Independent implementation of the documented layout;
//provenance in the header.

#include "sb/gamesave.h"

#include <cctype>

namespace sb::gamesave {

namespace {
bool keep(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '.' || c == '_' || c == '-' || c == ' ';
}

char hex(unsigned v) { return static_cast<char>(v < 10 ? '0' + v : 'A' + (v - 10)); }

bool is_device_base(const std::string& base_upper_trimmed) {
  const std::string& b = base_upper_trimmed;
  if (b == "CON" || b == "PRN" || b == "AUX" || b == "NUL") {
    return true;
  }
  if (b.size() == 4 && (b.rfind("COM", 0) == 0 || b.rfind("LPT", 0) == 0) &&
      b[3] >= '0' && b[3] <= '9') {
    return true;
  }
  return false;
}
}  // namespace

std::string encode_name(const std::string& name) {
  std::string out;
  out.reserve(name.size() + 8);
  for (unsigned char b : name) {
    if (keep(b) && b != '~') {
      out.push_back(static_cast<char>(b));
    } else {
      out.push_back('%');
      out.push_back(hex((b >> 4u) & 0xFu));
      out.push_back(hex(b & 0xFu));
    }
  }
  // Device / all-dots / trailing dot-or-space rule: escape one more char.
  std::string base = name;
  const auto dot = base.find('.');
  if (dot != std::string::npos) {
    base = base.substr(0, dot);
  }
  while (!base.empty() && base.back() == ' ') {
    base.pop_back();
  }
  std::string upper;
  upper.reserve(base.size());
  for (unsigned char c : base) {
    upper.push_back(static_cast<char>(std::toupper(c)));
  }
  bool all_dots = !name.empty();
  for (unsigned char c : name) {
    if (c != '.') {
      all_dots = false;
      break;
    }
  }
  if (!name.empty() && (is_device_base(upper) || all_dots)) {
    const unsigned char first = static_cast<unsigned char>(name[0]);
    char esc[3] = {'%', hex((first >> 4u) & 0xFu), hex(first & 0xFu)};
    out.replace(0, (first == '~' || !keep(first)) ? 3 : 1, esc, 3);
  }
  if (!out.empty() && (out.back() == '.' || out.back() == ' ')) {
    const char last = out.back();
    out.pop_back();
    out.push_back('%');
    out.push_back(hex((static_cast<unsigned char>(last) >> 4u) & 0xFu));
    out.push_back(hex(static_cast<unsigned char>(last) & 0xFu));
  }
  return out;
}

std::string decode_name(const std::string& file) {
  std::string out;
  out.reserve(file.size());
  for (std::size_t i = 0; i < file.size();) {
    if (file[i] == '%' && i + 2 < file.size()) {
      auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') {
          return c - '0';
        }
        if (c >= 'A' && c <= 'F') {
          return c - 'A' + 10;
        }
        if (c >= 'a' && c <= 'f') {
          return c - 'a' + 10;
        }
        return -1;
      };
      const int hi = hv(file[i + 1]), lo = hv(file[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 3;
        continue;
      }
    }
    out.push_back(file[i]);
    ++i;
  }
  return out;
}

Status validate_container_name(const std::string& name) {
  if (name.empty() || name.size() > kMaxContainerName) {
    return Status::Fail("container name must be 1..256 bytes");
  }
  return Status::Ok();
}

std::string provider_dir(const std::string& data_dir, const std::string& config) {
  const std::string id = config.empty() ? "default" : config;
  std::string d = data_dir;
  if (!d.empty() && d.back() != '/' && d.back() != '\\') {
    d.push_back('/');
  }
  return d + "gamesave/" + encode_name(id);
}

ValueOr<std::string> container_dir(const std::string& provider, const std::string& container) {
  if (!validate_container_name(container).ok()) {
    return ValueOr<std::string>::Err("bad container name");
  }
  std::string d = provider;
  if (!d.empty() && d.back() != '/' && d.back() != '\\') {
    d.push_back('/');
  }
  return ValueOr<std::string>::Of(d + encode_name(container));
}

std::string blob_path(const std::string& container, const std::string& blob) {
  std::string d = container;
  if (!d.empty() && d.back() != '/' && d.back() != '\\') {
    d.push_back('/');
  }
  return d + "b/" + encode_name(blob);
}

std::string display_path(const std::string& container) {
  std::string d = container;
  if (!d.empty() && d.back() != '/' && d.back() != '\\') {
    d.push_back('/');
  }
  return d + "display";
}

std::string tmp_for(const std::string& final_path, std::uint64_t counter) {
  const auto slash = final_path.find_last_of("/\\");
  const std::string dir =
      (slash == std::string::npos) ? "" : final_path.substr(0, slash + 1);
  const std::string base = (slash == std::string::npos) ? final_path : final_path.substr(slash + 1);
  return dir + kTmpPrefix + std::to_string(counter) + "." + base;
}

long long remaining_quota(long long used_bytes) {
  const long long rem = kQuotaBytes - used_bytes;
  return rem > 0 ? rem : 0;
}

}  // namespace sb::gamesave
