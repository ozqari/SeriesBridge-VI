// Title resolution: config decode, XML attrs, display name, pick rules.

#include "sb/title.h"

namespace sb::title {

std::optional<std::string> decode_text(const std::uint8_t* bytes,
                                       std::size_t count) {
  if (bytes == nullptr && count != 0) return std::nullopt;
  auto utf16 = [&](bool little_endian) -> std::optional<std::string> {
    std::size_t body_off = 2;
    if (count < 2 || (count - body_off) % 2 != 0) return std::nullopt;
    std::string out;
    out.reserve(count);
    for (std::size_t i = body_off; i + 1 < count; i += 2) {
      char16_t u = little_endian
                       ? static_cast<char16_t>(bytes[i] | (bytes[i + 1] << 8))
                       : static_cast<char16_t>((bytes[i] << 8) | bytes[i + 1]);
      if (u < 0x80) {
        out.push_back(static_cast<char>(u));
      } else if (u < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (u >> 6)));
        out.push_back(static_cast<char>(0x80 | (u & 0x3F)));
      } else {
        // Surrogates/unpaired units are not valid game config text here.
        if (u >= 0xD800 && u <= 0xDFFF) return std::nullopt;
        out.push_back(static_cast<char>(0xE0 | (u >> 12)));
        out.push_back(static_cast<char>(0x80 | ((u >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (u & 0x3F)));
      }
    }
    return out;
  };
  if (count >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE) {
    return utf16(true);
  }
  if (count >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF) {
    return utf16(false);
  }
  // UTF-8, validated in full (no lone surrogates/overlongs accepted blindly:
  // std::string must round-trip through a strict check).
  std::string s(reinterpret_cast<const char*>(bytes), count);
  std::size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<unsigned char>(s[i]);
    std::size_t len = 0;
    if (c < 0x80) {
      ++i;
      continue;
    } else if ((c & 0xE0) == 0xC0) {
      len = 1;
    } else if ((c & 0xF0) == 0xE0) {
      len = 2;
    } else if ((c & 0xF8) == 0xF0) {
      len = 3;
    } else {
      return std::nullopt;
    }
    if (i + len >= s.size()) return std::nullopt;
    for (std::size_t k = 1; k <= len; ++k) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) {
        return std::nullopt;
      }
    }
    i += len + 1;
  }
  return s;
}

std::string without_comments(const std::string& xml) {
  std::string out;
  out.reserve(xml.size());
  std::string rest = xml;
  for (;;) {
    const auto i = rest.find("<!--");
    if (i == std::string::npos) {
      out += rest;
      return out;
    }
    out += rest.substr(0, i);
    const auto j = rest.find("-->", i + 4);
    if (j == std::string::npos) return out;  // unterminated: rest is comment
    rest = rest.substr(j + 3);
  }
}

std::optional<std::string> decode_game_config(const std::uint8_t* bytes,
                                              std::size_t count) {
  auto text = decode_text(bytes, count);
  if (!text.has_value()) return std::nullopt;
  return without_comments(text.value());
}

namespace {

bool is_tag_boundary(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '/' ||
         c == '>';
}

}  // namespace

std::vector<std::string> xml_attrs(const std::string& xml,
                                  const std::string& tag,
                                  const std::string& attr) {
  std::vector<std::string> out;
  const std::string open = "<" + tag;
  const std::string key = attr + "=\"";
  std::size_t from = 0;
  while (from < xml.size()) {
    const auto i = xml.find(open, from);
    if (i == std::string::npos) break;
    from = i + open.size();
    if (from >= xml.size()) break;
    if (!is_tag_boundary(xml[from])) continue;
    const auto end = xml.find('>', from);
    if (end == std::string::npos) break;
    const std::string t = xml.substr(from, end - from);
    std::size_t pos = 0;
    while (pos < t.size()) {
      const auto k = t.find(key, pos);
      if (k == std::string::npos) break;
      if (k == 0 || t[k - 1] == ' ' || t[k - 1] == '\t' ||
          t[k - 1] == '\n' || t[k - 1] == '\r') {
        const auto a = k + key.size();
        const auto b = t.find('"', a);
        if (b != std::string::npos) {
          out.push_back(xml_unescape(t.substr(a, b - a)));
        }
        break;
      }
      pos = k + key.size();
    }
  }
  return out;
}

std::string xml_unescape(const std::string& v) {
  std::string out;
  out.reserve(v.size());
  std::string rest = v;
  while (!rest.empty()) {
    const auto i = rest.find('&');
    if (i == std::string::npos) {
      out += rest;
      return out;
    }
    out += rest.substr(0, i);
    rest = rest.substr(i);
    const auto end = rest.find(';');
    bool decoded = false;
    if (end != std::string::npos && end >= 2) {
      const std::string body = rest.substr(1, end - 1);
      char c = 0;
      bool named = true;
      if (body == "amp") {
        c = '&';
      } else if (body == "lt") {
        c = '<';
      } else if (body == "gt") {
        c = '>';
      } else if (body == "quot") {
        c = '"';
      } else if (body == "apos") {
        c = '\'';
      } else {
        named = false;
      }
      if (named) {
        out.push_back(c);
        rest = rest.substr(end + 1);
        decoded = true;
      } else {
        unsigned long n = 0;
        bool numeric = false;
        if (body.rfind("#x", 0) == 0 || body.rfind("#X", 0) == 0) {
          try {
            n = std::stoul(body.substr(2), nullptr, 16);
            numeric = n < 0x110000;
          } catch (...) {
            numeric = false;
          }
        } else if (!body.empty() && body[0] == '#') {
          try {
            n = std::stoul(body.substr(1), nullptr, 10);
            numeric = n < 0x110000;
          } catch (...) {
            numeric = false;
          }
        }
        if (numeric && n > 0 &&
            ((n < 0xD800) || (n > 0xDFFF && n < 0x110000))) {
          // Valid scalar value: UTF-8 encode (matches upstream char output).
          if (n < 0x80) {
            out.push_back(static_cast<char>(n));
          } else if (n < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (n >> 6)));
            out.push_back(static_cast<char>(0x80 | (n & 0x3F)));
          } else {
            out.push_back(static_cast<char>(0xE0 | (n >> 12)));
            out.push_back(static_cast<char>(0x80 | ((n >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (n & 0x3F)));
          }
          rest = rest.substr(end + 1);
          decoded = true;
        } else if (numeric) {
          // Surrogates / out-of-range: keep written.
          out += rest.substr(0, end + 1);
          rest = rest.substr(end + 1);
          decoded = true;
        }
      }
    }
    if (!decoded) {
      out.push_back('&');
      rest = rest.substr(1);
    }
  }
  return out;
}

std::optional<std::string> display_name_from_config(const std::string& xml) {
  auto vals = xml_attrs(xml, "ShellVisuals", "DefaultDisplayName");
  if (vals.empty()) return std::nullopt;
  const std::string& n = vals.front();
  if (n.empty()) return std::nullopt;
  // Trim ASCII whitespace for the emptiness/resource checks.
  std::size_t b = n.find_first_not_of(" \t\n\r");
  if (b == std::string::npos) return std::nullopt;
  if (n.compare(b, 12, "ms-resource:") == 0) return std::nullopt;
  return n;
}

std::pair<std::vector<std::string>, std::optional<std::string>>
read_game_config(const std::string& xml) {
  auto exes = xml_attrs(xml, "Executable", "Name");
  auto ids = xml_attrs(xml, "Identity", "Name");
  std::optional<std::string> id;
  if (!ids.empty()) id = ids.front();
  return {exes, id};
}

std::string sanitize_title(const std::string& raw) {
  std::string t;
  t.reserve(raw.size());
  for (char c : raw) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                    c == '-';
    t.push_back(ok ? c : '_');
  }
  // Non-ASCII bytes are never alphanumeric above: map them too.
  for (auto& c : t) {
    if (static_cast<unsigned char>(c) >= 0x80) c = '_';
  }
  if (t.empty()) return "title";
  return t;
}

Pick decide_pick(const std::string& root_display,
                 const std::vector<std::string>& top,
                 const std::vector<std::string>& deep) {
  const std::vector<std::string>& candidates =
      top.empty() ? deep : top;
  if (candidates.size() == 1) {
    return Pick{true, candidates.front(), ""};
  }
  if (candidates.empty()) {
    return Pick{false, "",
                "no game .exe file in " + root_display};
  }
  std::string list;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    if (i) list += ", ";
    list += candidates[i];
  }
  return Pick{false, "",
              "several .exe files (" + list +
                  ") - point to the game exe directly"};
}

Pick decide_config_exe(const std::string& root_display,
                       const std::vector<std::string>& listed,
                       const std::vector<std::string>& existing) {
  for (const auto& e : listed) {
    for (const auto& x : existing) {
      if (e == x) return Pick{true, e, ""};
    }
  }
  std::string list;
  for (std::size_t i = 0; i < listed.size(); ++i) {
    if (i) list += ", ";
    list += listed[i];
  }
  return Pick{false, "",
              "MicrosoftGame.config names " + list +
                  ", but there is no such file in " + root_display};
}

}  // namespace sb::title
