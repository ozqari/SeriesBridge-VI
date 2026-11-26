// Unit tests: versioned config load/validate/migrate/save.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include "sb/config.h"
#include "sb/json.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

sb::json::Value must_parse(const char* text) {
  auto r = sb::json::parse(text);
  if (!r.ok()) {
    std::printf("  fixture parse failed: %s\n", r.status().message().c_str());
    std::exit(2);
  }
  return std::move(r.value());
}

}  // namespace

int main() {
  using sb::config::load;

  // Full v2 config loads clean.
  {
    auto doc = must_parse(
        R"({"schema_version":2,
            "display":{"mode":"borderless","render_w":1280,"render_h":720,
                       "output_w":1920,"output_h":1080,"vsync":true},
            "rendering":{"upscaler":"bilinear","aspect":"preserve"},
            "memory":{"strategy":"auto","reservation_mb":0},
            "shaders":{"workers":8,"precompile":false}})");
    auto r = load(doc);
    CHECK(r.ok() && r.value().warnings.empty());
    CHECK(r.value().config.shaders.workers == 8);
    CHECK(!r.value().config.shaders.precompile);
  }
  // v1 migrates with a warning.
  {
    auto doc = must_parse(R"({"schema_version":1,"display":{"mode":"windowed"}})");
    auto r = load(doc);
    CHECK(r.ok());
    CHECK(!r.value().warnings.empty());
    CHECK(r.value().config.schema_version == 2);
    CHECK(r.value().config.rendering.upscaler == "bilinear");
  }
  // Empty object: all defaults.
  {
    auto doc = must_parse("{}");
    auto r = load(doc);
    CHECK(r.ok());
    CHECK(r.value().config.display.render_w == 1280);
  }
  // Rejections name the problem.
  {
    auto doc = must_parse(R"({"schema_version":9})");
    CHECK(!load(doc).ok());
  }
  {
    auto doc = must_parse(R"({"display":{"mode":"vr"}})");
    auto r = load(doc);
    CHECK(!r.ok());
  }
  {
    auto doc = must_parse(R"({"display":{"render_w":100}})");
    CHECK(!load(doc).ok());
  }
  {
    auto doc = must_parse(R"({"shaders":{"workers":0}})");
    CHECK(!load(doc).ok());
  }
  {
    auto doc = must_parse(R"({"memory":{"strategy":"cloud"}})");
    CHECK(!load(doc).ok());
  }
  {
    auto doc = must_parse(R"({"display":{"vsync":"yes"}})");
    CHECK(!load(doc).ok());
  }
  // Unknown keys tolerated with warnings.
  {
    auto doc = must_parse(R"({"bogus":1,"display":{"mode":"borderless","nope":2}})");
    auto r = load(doc);
    CHECK(r.ok());
    CHECK(r.value().warnings.size() == 2);
  }
  // Save produces loadable v2.
  {
    sb::config::Config c;
    c.display.mode = "fullscreen";
    const std::string path = "sb_test_config.json";
    CHECK(sb::config::save_file(path, c).ok());
    auto r = sb::config::load_file(path);
    CHECK(r.ok() && r.value().config.display.mode == "fullscreen");
    std::remove(path.c_str());
    CHECK(!sb::config::load_file("sb_test_config.json").ok());
  }

  std::printf("test_config: PASS\n");
  return 0;
}
