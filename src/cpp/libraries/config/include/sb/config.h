#pragma once
// Versioned SeriesBridge configuration: display, rendering, memory, shaders.
// Schema v2 is current; v1 (missing `rendering`) migrates with defaults.
// Unknown keys are tolerated with warnings; out-of-range or mistyped values
// are errors. The runtime is authoritative: it revalidates on load.

#include <string>
#include <vector>

#include "sb/json.h"
#include "sb/result.h"

namespace sb::config {

struct DisplayConfig {
  std::string mode = "borderless";  // windowed | borderless | fullscreen
  int render_w = 1280;
  int render_h = 720;
  int output_w = 1920;
  int output_h = 1080;
  bool vsync = true;
};

struct RenderingConfig {
  std::string upscaler = "bilinear";  // off | bilinear | fsr
  std::string aspect = "preserve";    // preserve | stretch
};

struct MemoryConfig {
  std::string strategy = "auto";  // auto | discrete | uma
  int reservation_mb = 0;         // 0 = derive from low-settings heuristic
};

struct ShaderConfig {
  int workers = 4;       // 1..64
  bool precompile = true;
};

struct Config {
  int schema_version = 2;
  DisplayConfig display;
  RenderingConfig rendering;
  MemoryConfig memory;
  ShaderConfig shaders;
};

struct LoadResult {
  Config config;
  std::vector<std::string> warnings;  // unknown keys, migrations
};

ValueOr<LoadResult> load(const json::Value& doc);
ValueOr<LoadResult> load_file(const std::string& path);
Status save_file(const std::string& path, const Config& config);
json::Value to_json(const Config& config);

}  // namespace sb::config
