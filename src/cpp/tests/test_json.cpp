// Unit tests: JSON parser/serializer. Fixtures are inline strings.

#include <cstdio>
#include <string>
#include <utility>

#include "sb/json.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

bool parse_ok(const char* text, sb::json::Value& out) {
  auto r = sb::json::parse(text);
  if (!r.ok()) {
    std::printf("  parse failed: %s\n", r.status().message().c_str());
    return false;
  }
  out = std::move(r.value());
  return true;
}

}  // namespace

int main() {
  using sb::json::Value;
  Value v;
  // Scalars and nesting.
  CHECK(parse_ok("null", v) && v.is_null());
  CHECK(parse_ok("true", v) && v.type() == Value::Type::Bool && v.boolean());
  CHECK(parse_ok("  -12.5e2  ", v) && v.type() == Value::Type::Number && v.number() == -1250.0);
  CHECK(parse_ok("\"a\\n\\u00e9\\ud83d\\ude00\"", v) && v.string() == "a\n\xC3\xA9\xF0\x9F\x98\x80");
  CHECK(parse_ok("{\"a\":[1,{\"b\":false}],\"c\":null}", v));
  CHECK(v.find("a")->array()[1].find("b")->boolean() == false);
  CHECK(v.find("c")->is_null());
  CHECK(v.find("missing") == nullptr);

  // Rejections.
  CHECK(!sb::json::parse("").ok());
  CHECK(!sb::json::parse("{").ok());
  CHECK(!sb::json::parse("[1,]").ok());
  CHECK(!sb::json::parse("{\"a\"}").ok());
  CHECK(!sb::json::parse("nul").ok());
  CHECK(!sb::json::parse("01x").ok());
  CHECK(!sb::json::parse("01").ok());  // no leading zeros per JSON grammar
  CHECK(!sb::json::parse("1e").ok());
  CHECK(!sb::json::parse("\"\\ud800\"").ok());      // lone high surrogate
  CHECK(!sb::json::parse("\"\\udc00\"").ok());      // lone low surrogate
  CHECK(!sb::json::parse("\"abc").ok());            // unterminated
  CHECK(!sb::json::parse("\"a\x01\"").ok());        // raw control char
  CHECK(!sb::json::parse("[1] trailing").ok());
  CHECK(!sb::json::parse("1e999").ok());            // out of range
  std::string deep;
  for (int i = 0; i < 100; ++i) {
    deep.push_back('[');
  }
  CHECK(!sb::json::parse(deep).ok());  // depth cap

  // Serializer round-trip incl. escapes and number fidelity.
  Value doc = Value::object({
      {"s", Value::str("q\"\\line\n")},
      {"n", Value::number(0.1)},
      {"a", Value::array({Value::boolean(true), Value()})},
  });
  const std::string flat = sb::json::serialize(doc);
  Value back;
  CHECK(parse_ok(flat.c_str(), back));
  CHECK(back.find("s")->string() == "q\"\\line\n");
  CHECK(back.find("n")->number() == 0.1);
  CHECK(back.find("a")->array().size() == 2);
  const std::string pretty = sb::json::serialize_pretty(doc);
  CHECK(pretty.find('\n') != std::string::npos);
  Value back2;
  CHECK(parse_ok(pretty.c_str(), back2));
  CHECK(sb::json::serialize(back2) == flat);

  std::printf("test_json: PASS\n");
  return 0;
}
