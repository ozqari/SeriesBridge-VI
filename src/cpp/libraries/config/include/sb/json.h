#pragma once
// Minimal JSON subset: null, bool, number, string, array, object.
// Parser enforces an input cap and a nesting-depth cap; the writer escapes
// all control characters. Numbers are IEEE doubles; infinities/NaN are
// rejected on input. Used for profiles, settings, and report.json.

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sb/result.h"

namespace sb::json {

class Value {
 public:
  using Array = std::vector<Value>;
  using Object = std::vector<std::pair<std::string, Value>>;

  enum class Type { Null, Bool, Number, String, Array, Object };

  Value();  // null
  static Value boolean(bool b);
  static Value number(double n);
  static Value str(std::string s);
  static Value array(Array a);
  static Value object(Object o);

  [[nodiscard]] Type type() const { return type_; }
  [[nodiscard]] bool is_null() const { return type_ == Type::Null; }
  [[nodiscard]] bool boolean() const { return boolean_; }
  [[nodiscard]] double number() const { return number_; }
  [[nodiscard]] const std::string& string() const { return string_; }
  [[nodiscard]] const Array& array() const { return array_; }
  [[nodiscard]] const Object& object() const { return object_; }
  // Object member lookup; nullptr when absent or not an object.
  [[nodiscard]] const Value* find(std::string_view key) const;

 private:
  Type type_ = Type::Null;
  bool boolean_ = false;
  double number_ = 0.0;
  std::string string_;
  Array array_;
  Object object_;
};

// Parses exactly one value; trailing non-whitespace is an error.
ValueOr<Value> parse(std::string_view text);

std::string serialize(const Value& v);
std::string serialize_pretty(const Value& v);

}  // namespace sb::json
