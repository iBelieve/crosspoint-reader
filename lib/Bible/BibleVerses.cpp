#include "BibleVerses.h"

#include <algorithm>
#include <cstring>

namespace bible {

bool isVerseSpan(const char* tag, const char** attributes) {
  if (!attributes || strcmp(tag, "span") != 0) return false;
  for (int i = 0; attributes[i]; i += 2) {
    if (strcmp(attributes[i], "class") == 0) return strcmp(attributes[i + 1], "v") == 0;
  }
  return false;
}

bool isPoetryParagraph(const char* tag, const char* className) {
  return strcmp(tag, "p") == 0 && strcmp(className, "poetry") == 0;
}

bool isPsalmTitleParagraph(const char* tag, const char* className) {
  return strcmp(tag, "p") == 0 && strcmp(className, "psalm-title") == 0;
}

bool isChapterHeading(const char* tag, const char* className) {
  return strcmp(tag, "h4") == 0 && strcmp(className, "chapter") == 0;
}

void HiddenVerses::hide(const uint32_t offset) {
  if (pending) return;
  hiddenAt = offset;
  pending = true;
}

void HiddenVerses::attach(const uint32_t offset) {
  pending = false;
  marks.push_back({hiddenAt, offset});
}

uint32_t HiddenVerses::lineStart(const uint32_t offset) const {
  const auto mark = std::lower_bound(marks.begin(), marks.end(), offset,
                                     [](const Mark& m, const uint32_t value) { return m.word < value; });
  return mark != marks.end() && mark->word == offset ? mark->hidden : offset;
}

}  // namespace bible
