// Strict small JSON parser + serializer. Every allocation is bounded by the
// input size; nesting depth is capped; malformed input names its position.

#include "sb/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sb::json {

namespace {
constexpr std::size_t kMaxInput = 8u * 1024u * 1024u;
constexpr int kMaxDepth = 64;
}  // namespace

Value::Value() = default;

Value Value::boolean(bool b) {
  Value v;
  v.type_ = Type::Bool;
  v.boolean_ = b;
  return v;
}

Value Value::number(double n) {
  Value v;
  v.type_ = Type::Number;
  v.number_ = n;
  return v;
}

Value Value::str(std::string s) {
  Value v;
  v.type_ = Type::String;
  v.string_ = std::move(s);
  return v;
}

Value Value::array(Array a) {
  Value v;
  v.type_ = Type::Array;
  v.array_ = std::move(a);
  return v;
}

Value Value::object(Object o) {
  Value v;
  v.type_ = Type::Object;
  v.object_ = std::move(o);
  return v;
}

const Value* Value::find(std::string_view key) const {
  if (type_ != Type::Object) {
    return nullptr;
  }
  for (const auto& kv : object_) {
    if (kv.first == key) {
      return &kv.second;
    }
  }
  return nullptr;
}

namespace {

class Parser {
 public:
  explicit Parser(std::string_view text) : t_(text) {}

  ValueOr<Value> run() {
    skip_ws();
    auto v = parse_value(0);
    if (!v.ok()) {
      return v;
    }
    skip_ws();
    if (pos_ != t_.size()) {
      return fail("trailing characters after value");
    }
    return v;
  }

 private:
  ValueOr<Value> fail(const std::string& what) {
    char buf[128] = {};
    std::snprintf(buf, sizeof(buf), "%s at byte %zu", what.c_str(), pos_);
    return ValueOr<Value>::Err(buf);
  }

  void skip_ws() {
    while (pos_ < t_.size() &&
           (t_[pos_] == ' ' || t_[pos_] == '\t' || t_[pos_] == '\n' || t_[pos_] == '\r')) {
      ++pos_;
    }
  }

  ValueOr<Value> parse_value(int depth) {
    if (depth > kMaxDepth) {
      return fail("nesting too deep");
    }
    if (pos_ >= t_.size()) {
      return fail("unexpected end");
    }
    const char c = t_[pos_];
    if (c == '{') {
      return parse_object(depth);
    }
    if (c == '[') {
      return parse_array(depth);
    }
    if (c == '"') {
      std::string s;
      if (!parse_string(s)) {
        return fail("bad string");
      }
      return ValueOr<Value>::Of(Value::str(std::move(s)));
    }
    if (c == 't' || c == 'f' || c == 'n') {
      return parse_literal();
    }
    return parse_number();
  }

  ValueOr<Value> parse_object(int depth) {
    ++pos_;  // {
    Value::Object obj;
    skip_ws();
    if (pos_ < t_.size() && t_[pos_] == '}') {
      ++pos_;
      return ValueOr<Value>::Of(Value::object(std::move(obj)));
    }
    for (;;) {
      skip_ws();
      if (pos_ >= t_.size() || t_[pos_] != '"') {
        return fail("expected object key");
      }
      std::string key;
      if (!parse_string(key)) {
        return fail("bad object key");
      }
      skip_ws();
      if (pos_ >= t_.size() || t_[pos_] != ':') {
        return fail("expected ':'");
      }
      ++pos_;
      skip_ws();
      auto v = parse_value(depth + 1);
      if (!v.ok()) {
        return v;
      }
      obj.emplace_back(std::move(key), std::move(v.value()));
      skip_ws();
      if (pos_ >= t_.size()) {
        return fail("unterminated object");
      }
      if (t_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (t_[pos_] == '}') {
        ++pos_;
        return ValueOr<Value>::Of(Value::object(std::move(obj)));
      }
      return fail("expected ',' or '}'");
    }
  }

  ValueOr<Value> parse_array(int depth) {
    ++pos_;  // [
    Value::Array arr;
    skip_ws();
    if (pos_ < t_.size() && t_[pos_] == ']') {
      ++pos_;
      return ValueOr<Value>::Of(Value::array(std::move(arr)));
    }
    for (;;) {
      skip_ws();
      auto v = parse_value(depth + 1);
      if (!v.ok()) {
        return v;
      }
      arr.push_back(std::move(v.value()));
      skip_ws();
      if (pos_ >= t_.size()) {
        return fail("unterminated array");
      }
      if (t_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (t_[pos_] == ']') {
        ++pos_;
        return ValueOr<Value>::Of(Value::array(std::move(arr)));
      }
      return fail("expected ',' or ']'");
    }
  }

  bool parse_hex4(std::uint32_t& out) {
    if (pos_ + 4 > t_.size()) {
      return false;
    }
    out = 0;
    for (int i = 0; i < 4; ++i) {
      const char c = t_[pos_ + i];
      out <<= 4;
      if (c >= '0' && c <= '9') {
        out |= static_cast<std::uint32_t>(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        out |= static_cast<std::uint32_t>(c - 'a' + 10);
      } else if (c >= 'A' && c <= 'F') {
        out |= static_cast<std::uint32_t>(c - 'A' + 10);
      } else {
        return false;
      }
    }
    pos_ += 4;
    return true;
  }

  void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
      out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }

  bool parse_string(std::string& out) {
    // t_[pos_] == '"'
    ++pos_;
    while (pos_ < t_.size()) {
      const char c = t_[pos_++];
      if (c == '"') {
        return true;
      }
      if (c == '\\') {
        if (pos_ >= t_.size()) {
          return false;
        }
        const char e = t_[pos_++];
        switch (e) {
          case '"':
            out.push_back('"');
            break;
          case '\\':
            out.push_back('\\');
            break;
          case '/':
            out.push_back('/');
            break;
          case 'b':
            out.push_back('\b');
            break;
          case 'f':
            out.push_back('\f');
            break;
          case 'n':
            out.push_back('\n');
            break;
          case 'r':
            out.push_back('\r');
            break;
          case 't':
            out.push_back('\t');
            break;
          case 'u': {
            std::uint32_t cp = 0;
            if (!parse_hex4(cp)) {
              return false;
            }
            if (cp >= 0xD800 && cp <= 0xDBFF) {
              // High surrogate: must be followed by \uDC00-\uDFFF.
              if (pos_ + 6 > t_.size() || t_[pos_] != '\\' || t_[pos_ + 1] != 'u') {
                return false;
              }
              pos_ += 2;
              std::uint32_t lo = 0;
              if (!parse_hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) {
                return false;
              }
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
              return false;  // lone low surrogate
            }
            append_utf8(out, cp);
            break;
          }
          default:
            return false;
        }
        continue;
      }
      if (static_cast<unsigned char>(c) < 0x20) {
        return false;  // unescaped control character
      }
      out.push_back(c);
    }
    return false;  // unterminated
  }

  ValueOr<Value> parse_literal() {
    if (t_.substr(pos_, 4) == "true") {
      pos_ += 4;
      return ValueOr<Value>::Of(Value::boolean(true));
    }
    if (t_.substr(pos_, 5) == "false") {
      pos_ += 5;
      return ValueOr<Value>::Of(Value::boolean(false));
    }
    if (t_.substr(pos_, 4) == "null") {
      pos_ += 4;
      return ValueOr<Value>::Of(Value());
    }
    return fail("bad literal");
  }

  ValueOr<Value> parse_number() {
    const std::size_t start = pos_;
    if (pos_ < t_.size() && (t_[pos_] == '-' || t_[pos_] == '+')) {
      ++pos_;
    }
    if (pos_ < t_.size() && t_[pos_] == '0' && pos_ + 1 < t_.size() && t_[pos_ + 1] >= '0' &&
        t_[pos_ + 1] <= '9') {
      return fail("leading zeros are not valid JSON");
    }
    bool any = false;
    while (pos_ < t_.size() && t_[pos_] >= '0' && t_[pos_] <= '9') {
      ++pos_;
      any = true;
    }
    if (pos_ < t_.size() && t_[pos_] == '.') {
      ++pos_;
      while (pos_ < t_.size() && t_[pos_] >= '0' && t_[pos_] <= '9') {
        ++pos_;
        any = true;
      }
    }
    if (pos_ < t_.size() && (t_[pos_] == 'e' || t_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < t_.size() && (t_[pos_] == '-' || t_[pos_] == '+')) {
        ++pos_;
      }
      bool exp = false;
      while (pos_ < t_.size() && t_[pos_] >= '0' && t_[pos_] <= '9') {
        ++pos_;
        exp = true;
      }
      if (!exp) {
        return fail("bad number exponent");
      }
    }
    if (!any || pos_ == start) {
      return fail("bad number");
    }
    // strtod on a bounded copy; strtod itself reads only digits.
    const std::string tok(t_.substr(start, pos_ - start));
    if (tok.size() > 64) {
      return fail("number token too long");
    }
    char* end = nullptr;
    const double d = std::strtod(tok.c_str(), &end);
    if (end != tok.c_str() + tok.size() || !std::isfinite(d)) {
      return fail("number out of range");
    }
    return ValueOr<Value>::Of(Value::number(d));
  }

  std::string_view t_;
  std::size_t pos_ = 0;
};

void write_escaped(std::string& out, std::string_view s) {
  out.push_back('"');
  for (unsigned char c : s) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buf[8] = {};
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}

void write_value(std::string& out, const Value& v, int indent, int depth) {
  switch (v.type()) {
    case Value::Type::Null:
      out += "null";
      return;
    case Value::Type::Bool:
      out += v.boolean() ? "true" : "false";
      return;
    case Value::Type::Number: {
      char buf[32] = {};
      std::snprintf(buf, sizeof(buf), "%.17g", v.number());
      out += buf;
      return;
    }
    case Value::Type::String:
      write_escaped(out, v.string());
      return;
    case Value::Type::Array: {
      out.push_back('[');
      bool first = true;
      for (const auto& e : v.array()) {
        if (!first) {
          out.push_back(',');
        }
        first = false;
        if (indent >= 0) {
          out.push_back('\n');
          out.append(static_cast<std::size_t>((depth + 1) * indent), ' ');
        }
        write_value(out, e, indent, depth + 1);
      }
      if (indent >= 0 && !v.array().empty()) {
        out.push_back('\n');
        out.append(static_cast<std::size_t>(depth * indent), ' ');
      }
      out.push_back(']');
      return;
    }
    case Value::Type::Object: {
      out.push_back('{');
      bool first = true;
      for (const auto& kv : v.object()) {
        if (!first) {
          out.push_back(',');
        }
        first = false;
        if (indent >= 0) {
          out.push_back('\n');
          out.append(static_cast<std::size_t>((depth + 1) * indent), ' ');
        }
        write_escaped(out, kv.first);
        out.push_back(':');
        if (indent >= 0) {
          out.push_back(' ');
        }
        write_value(out, kv.second, indent, depth + 1);
      }
      if (indent >= 0 && !v.object().empty()) {
        out.push_back('\n');
        out.append(static_cast<std::size_t>(depth * indent), ' ');
      }
      out.push_back('}');
      return;
    }
  }
}

}  // namespace

ValueOr<Value> parse(std::string_view text) {
  if (text.size() > kMaxInput) {
    return ValueOr<Value>::Err("input exceeds 8 MiB cap");
  }
  Parser p(text);
  return p.run();
}

std::string serialize(const Value& v) {
  std::string out;
  write_value(out, v, -1, 0);
  return out;
}

std::string serialize_pretty(const Value& v) {
  std::string out;
  write_value(out, v, 2, 0);
  return out;
}

}  // namespace sb::json
