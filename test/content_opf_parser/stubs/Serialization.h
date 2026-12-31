#pragma once

#include <string>
#include <vector>

#include "Epub.h"

namespace serialization {

// One entry per stored string; a file position is an index.
inline std::vector<std::string> storedStrings;

inline void writeString(HalFile& file, const std::string& value) {
  storedStrings.resize(file.position());
  storedStrings.push_back(value);
  file.seek(storedStrings.size());
}
constexpr size_t MAX_STRING_BYTES = 4096;
inline bool tryReadString(HalFile& file, std::string& out, size_t) {
  out.clear();
  if (file.position() >= storedStrings.size()) return false;
  out = storedStrings[file.position()];
  file.seek(file.position() + 1);
  return true;
}

}  // namespace serialization
