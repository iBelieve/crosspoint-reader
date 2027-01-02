#pragma once

#include <cstdint>
#include <limits>
#include <string>

// Lays out part of a Bible chapter, with the verses in the chapter's title and a note under it. Such a layout has a
// cache file of its own. Offsets count visible text like the rest of the parser, so they match the whole chapter's.
struct ChapterExcerpt {
  static constexpr uint32_t TO_THE_END = std::numeric_limits<uint32_t>::max();

  std::string note;
  uint32_t start = 0;
  uint32_t end = TO_THE_END;
  std::string verses;  // such as "1–12"; empty for the whole chapter

  // 0 for the whole chapter without a note.
  uint32_t signature() const {
    if (note.empty() && verses.empty() && start == 0 && end == TO_THE_END) return 0;
    uint32_t hash = 2166136261U;
    const auto mix = [&hash](const uint32_t value) {
      hash ^= value;
      hash *= 16777619U;
    };
    mix(start);
    mix(end);
    for (const char c : note) mix(static_cast<uint8_t>(c));
    mix(0);
    for (const char c : verses) mix(static_cast<uint8_t>(c));
    return hash == 0 ? 1 : hash;
  }
};
