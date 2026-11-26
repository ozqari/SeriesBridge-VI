// Versioned config load/validate/migrate/save. All limits are explicit;
// every error names the dotted path of the offending value.

#include "sb/config.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>

namespace sb::config {

namespace {

bool in_list(const std::string& v, std::initializer_list<const char*> opts) {
  for (const char* o : opts) {
    if (v == o) {
      return true;
    }
  }
  return false;
}

bool get_int(const json::Value& obj, const std::string& key, int& out, std::string& err,
             const std::string& path) {
  const json::Value* v = obj.find(key);
  if (!v) {
    return true;  // absent: keep default
  }
  if (v->type() != json::Value::Type::Number || std::floor(v->number()) != v->number() ||
      v->number() < -2147483648.0 || v->number() > 2147483647.0) {
    err = path + key + ": want integer";
    return false;
  }
  out = static_cast<int>(v->number());
  return true;
}

bool get_bool(const json::Value& obj, const std::string& key, bool& out, std::string& err,
              const std::string& path) {
  const json::Value* v = obj.find(key);
  if (!v) {
    return true;
  }
  if (v->type() != json::Value::Type::Bool) {
    err = path + key + ": want boolean";
    return false;
  }
  out = v->boolean();
  return true;
}

bool get_string(const json::Value& obj, const std::string& key, std::string& out, std::string& err,
                const std::string& path) {
  const json::Value* v = obj.find(key);
  if (!v) {
    return true;
  }
  if (v->type() != json::Value::Type::String) {
    err = path + key + ": want string";
    return false;
  }
  out = v->string();
  return true;
}

void check_known(const json::Value& obj, std::initializer_list<const char*> known,
                 const std::string& path, std::vector<std::string>& warnings) {
  if (obj.type() != json::Value::Type::Object) {
    return;
  }
  for (const auto& kv : obj.object()) {
    if (!in_list(kv.first, known)) {
      warnings.push_back(path + kv.first + ": unknown key ignored");
    }
  }
}

bool valid_dim(int v) { return v >= 320 && v <= 16384; }

}  // namespace

ValueOr<LoadResult> load(const json::Value& doc) {
  if (doc.type() != json::Value::Type::Object) {
    return ValueOr<LoadResult>::Err("config: root must be an object");
  }
  LoadResult res;
  std::string err;
  int schema = 2;
  if (!get_int(doc, "schema_version", schema, err, "")) {
    return ValueOr<LoadResult>::Err("config: " + err);
  }
  if (schema < 1 || schema > 2) {
    return ValueOr<LoadResult>::Err("config: unsupported schema_version (want 1..2)");
  }
  res.config.schema_version = 2;
  check_known(doc, {"schema_version", "display", "rendering", "memory", "shaders"}, "",
              res.warnings);

  if (const json::Value* d = doc.find("display")) {
    if (d->type() != json::Value::Type::Object) {
      return ValueOr<LoadResult>::Err("config: display must be an object");
    }
    auto& dc = res.config.display;
    if (!get_string(*d, "mode", dc.mode, err, "display.") ||
        !get_int(*d, "render_w", dc.render_w, err, "display.") ||
        !get_int(*d, "render_h", dc.render_h, err, "display.") ||
        !get_int(*d, "output_w", dc.output_w, err, "display.") ||
        !get_int(*d, "output_h", dc.output_h, err, "display.") ||
        !get_bool(*d, "vsync", dc.vsync, err, "display.")) {
      return ValueOr<LoadResult>::Err("config: " + err);
    }
    check_known(*d, {"mode", "render_w", "render_h", "output_w", "output_h", "vsync"}, "display.",
                res.warnings);
    if (!in_list(dc.mode, {"windowed", "borderless", "fullscreen"})) {
      return ValueOr<LoadResult>::Err("config: display.mode must be windowed|borderless|fullscreen");
    }
    if (!valid_dim(dc.render_w) || !valid_dim(dc.render_h) || !valid_dim(dc.output_w) ||
        !valid_dim(dc.output_h)) {
      return ValueOr<LoadResult>::Err("config: resolutions must be 320..16384 per axis");
    }
  }

  if (const json::Value* r = doc.find("rendering")) {
    if (r->type() != json::Value::Type::Object) {
      return ValueOr<LoadResult>::Err("config: rendering must be an object");
    }
    auto& rc = res.config.rendering;
    if (!get_string(*r, "upscaler", rc.upscaler, err, "rendering.") ||
        !get_string(*r, "aspect", rc.aspect, err, "rendering.")) {
      return ValueOr<LoadResult>::Err("config: " + err);
    }
    check_known(*r, {"upscaler", "aspect"}, "rendering.", res.warnings);
    if (!in_list(rc.upscaler, {"off", "bilinear", "fsr"})) {
      return ValueOr<LoadResult>::Err("config: rendering.upscaler must be off|bilinear|fsr");
    }
    if (!in_list(rc.aspect, {"preserve", "stretch"})) {
      return ValueOr<LoadResult>::Err("config: rendering.aspect must be preserve|stretch");
    }
  } else if (schema == 1) {
    res.warnings.push_back("migrated v1 config: rendering defaults applied (bilinear, preserve)");
  }

  if (const json::Value* m = doc.find("memory")) {
    if (m->type() != json::Value::Type::Object) {
      return ValueOr<LoadResult>::Err("config: memory must be an object");
    }
    auto& mc = res.config.memory;
    if (!get_string(*m, "strategy", mc.strategy, err, "memory.") ||
        !get_int(*m, "reservation_mb", mc.reservation_mb, err, "memory.")) {
      return ValueOr<LoadResult>::Err("config: " + err);
    }
    check_known(*m, {"strategy", "reservation_mb"}, "memory.", res.warnings);
    if (!in_list(mc.strategy, {"auto", "discrete", "uma"})) {
      return ValueOr<LoadResult>::Err("config: memory.strategy must be auto|discrete|uma");
    }
    if (mc.reservation_mb < 0 || mc.reservation_mb > 131072) {
      return ValueOr<LoadResult>::Err("config: memory.reservation_mb must be 0..131072");
    }
  }

  if (const json::Value* s = doc.find("shaders")) {
    if (s->type() != json::Value::Type::Object) {
      return ValueOr<LoadResult>::Err("config: shaders must be an object");
    }
    auto& sc = res.config.shaders;
    if (!get_int(*s, "workers", sc.workers, err, "shaders.") ||
        !get_bool(*s, "precompile", sc.precompile, err, "shaders.")) {
      return ValueOr<LoadResult>::Err("config: " + err);
    }
    check_known(*s, {"workers", "precompile"}, "shaders.", res.warnings);
    if (sc.workers < 1 || sc.workers > 64) {
      return ValueOr<LoadResult>::Err("config: shaders.workers must be 1..64");
    }
  }

  return ValueOr<LoadResult>::Of(std::move(res));
}

ValueOr<LoadResult> load_file(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    return ValueOr<LoadResult>::Err("config: cannot open " + path);
  }
  f.seekg(0, std::ios::end);
  const auto size = f.tellg();
  if (size < 0 || size > 1024 * 1024) {
    return ValueOr<LoadResult>::Err("config: file size out of range (max 1 MiB)");
  }
  f.seekg(0);
  std::string text(static_cast<std::size_t>(size), '\0');
  if (!text.empty() && !f.read(text.data(), static_cast<std::streamsize>(text.size()))) {
    return ValueOr<LoadResult>::Err("config: short read of " + path);
  }
  auto doc = json::parse(text);
  if (!doc.ok()) {
    return ValueOr<LoadResult>::Err("config: " + doc.status().message());
  }
  return load(doc.value());
}

json::Value to_json(const Config& c) {
  using json::Value;
  return Value::object({
      {"schema_version", Value::number(c.schema_version)},
      {"display",
       Value::object({
           {"mode", Value::str(c.display.mode)},
           {"render_w", Value::number(c.display.render_w)},
           {"render_h", Value::number(c.display.render_h)},
           {"output_w", Value::number(c.display.output_w)},
           {"output_h", Value::number(c.display.output_h)},
           {"vsync", Value::boolean(c.display.vsync)},
       })},
      {"rendering",
       Value::object({
           {"upscaler", Value::str(c.rendering.upscaler)},
           {"aspect", Value::str(c.rendering.aspect)},
       })},
      {"memory",
       Value::object({
           {"strategy", Value::str(c.memory.strategy)},
           {"reservation_mb", Value::number(c.memory.reservation_mb)},
       })},
      {"shaders",
       Value::object({
           {"workers", Value::number(c.shaders.workers)},
           {"precompile", Value::boolean(c.shaders.precompile)},
       })},
  });
}

Status save_file(const std::string& path, const Config& config) {
  const std::string tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) {
      return Status::Fail("config: cannot open temp file");
    }
    f << json::serialize_pretty(to_json(config)) << "\n";
    f.flush();
    if (!f) {
      return Status::Fail("config: failed writing temp file");
    }
  }
  std::error_code ec;
  std::filesystem::rename(tmp, path, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return Status::Fail("config: atomic rename failed");
  }
  return Status::Ok();
}

}  // namespace sb::config
