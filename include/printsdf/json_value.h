#pragma once

#include <string>
#include <utility>
#include <vector>

namespace printsdf {

// Minimal JSON DOM: enough for scene files (objects, arrays, numbers, strings).
struct JValue {
  enum class Type { kNull, kBool, kNumber, kString, kArray, kObject };

  Type type = Type::kNull;
  bool boolean = false;
  double number = 0.0;
  std::string string;
  std::vector<JValue> array;
  std::vector<std::pair<std::string, JValue>> object;

  const JValue* find(const std::string& key) const;
  double number_or(double fallback) const { return type == Type::kNumber ? number : fallback; }
  bool bool_or(bool fallback) const { return type == Type::kBool ? boolean : fallback; }
  const std::string& string_or(const std::string& fallback) const {
    return type == Type::kString ? string : fallback;
  }
};

// Returns a null value and sets *ok = false on malformed input.
JValue parse_json(const std::string& text, bool* ok);

}  // namespace printsdf
