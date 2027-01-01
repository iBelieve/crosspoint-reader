#pragma once

#include <cstdint>
#include <vector>

// Verse numbers in a Bible chapter's XHTML.
namespace bible {

bool isVerseSpan(const char* tag, const char** attributes);

// The heading that every chapter opens with.
bool isChapterTitle(const char* tag, const char* className);

// Poetry and lists: one line per <br/>, each wrapped at its own indent and never justified.
bool isLineParagraph(const char* tag, const char* className);

// The layout cache header's imageRendering byte. Its high bits mark hidden verse
// numbers, a layout built with the Bible's rules, and one built with the devotional's.
constexpr uint8_t HIDDEN_VERSES_BIT = 0x80;
constexpr uint8_t BIBLE_LAYOUT_BIT = 0x40;
constexpr uint8_t DEVOTIONAL_LAYOUT_BIT = 0x10;
constexpr uint8_t encodeImageRendering(const uint8_t value, const bool hideVerses, const bool bibleLayout = false,
                                       const bool devotionalLayout = false) {
  return static_cast<uint8_t>(value | (hideVerses ? HIDDEN_VERSES_BIT : 0) | (bibleLayout ? BIBLE_LAYOUT_BIT : 0) |
                              (devotionalLayout ? DEVOTIONAL_LAYOUT_BIT : 0));
}

// Offsets of the hidden verse numbers in the paragraph being laid out.
class HiddenVerses {
 public:
  void clear() { marks.clear(); }
  // A hidden number begins at `offset`.
  void hide(uint32_t offset);
  // The next drawn word begins at `offset`.
  void word(uint32_t offset) {
    if (pending) attach(offset);
  }
  // The start of a line whose first drawn character is at `offset`.
  uint32_t lineStart(uint32_t offset) const;

 private:
  struct Mark {
    uint32_t hidden;
    uint32_t word;
  };
  void attach(uint32_t offset);
  std::vector<Mark> marks;
  uint32_t hiddenAt = 0;
  bool pending = false;
};

}  // namespace bible
