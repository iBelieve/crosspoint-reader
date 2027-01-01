#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "ReadingPlan.h"

// Lines of tab-separated fields, as in the plan and lectionary files.
namespace readingplan {

// Returns the number of fields, or Size + 1 when there are more.
template <size_t Size>
size_t splitFields(std::string_view line, std::string_view (&fields)[Size]) {
  for (size_t count = 0; count < Size; ++count) {
    const size_t tab = line.find('\t');
    fields[count] = line.substr(0, tab);
    if (tab == std::string_view::npos) return count + 1;
    line.remove_prefix(tab + 1);
  }
  return Size + 1;
}

// True for a control character other than the tab between fields.
inline bool hasControlByte(const std::string_view line) {
  return std::any_of(line.begin(), line.end(), [](const char c) {
    const auto byte = static_cast<unsigned char>(c);
    return (byte < 0x20 && c != '\t') || byte == 0x7F;
  });
}

inline bool isName(const std::string_view name) { return !name.empty() && name.size() <= MAX_TITLE_BYTES; }

}  // namespace readingplan
