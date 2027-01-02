#if CROSSPOINT_BIBLE

#include "VerseTextOffset.h"

#include <BibleVerses.h>
#include <HalStorage.h>
#include <Logging.h>
#include <XmlParserUtils.h>
#include <expat.h>

#include <algorithm>

#include "Epub/VisibleTextUtils.h"

namespace {

constexpr int READ_SIZE = 1024;
constexpr int MAX_VERSE = 999;

struct Scanner {
  XML_Parser parser = nullptr;
  bool byVerse = false;
  VerseRange* range = nullptr;  // when set, finds the verses from targetVerse to lastVerse
  int lastVerse = 0;
  int lastSeen = 0;          // the last verse in the range
  uint32_t lastTextEnd = 0;  // where the last text outside headings and verse numbers ended
  uint32_t targetOffset = 0;
  int targetVerse = 0;
  uint32_t offset = 0;
  VisibleTextUtils::Scope scope{};
  int depth = 0;  // inside a verse wrapper
  int verse = 0;
  uint32_t verseOffset = 0;
  int headingDepth = 0;
  int found = 0;
  uint32_t foundOffset = 0;
  bool done = false;

  void stop() {
    done = true;
    XML_StopParser(parser, XML_FALSE);
  }
};

bool isHeading(const XML_Char* name) {
  return (name[0] == 'h' || name[0] == 'H') && name[1] >= '1' && name[1] <= '6' && name[2] == '\0';
}

bool isSpace(const uint32_t cp) { return cp == ' ' || (cp >= '\t' && cp <= '\r') || cp == 0xA0; }

void XMLCALL onStart(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto& s = *static_cast<Scanner*>(userData);
  s.scope.enterElement(name);
  if (s.headingDepth > 0 || isHeading(name)) s.headingDepth++;
  if (s.depth > 0) {
    s.depth++;
  } else if (s.scope.counts() && bible::isVerseSpan(name, atts)) {
    s.depth = 1;
    s.verse = 0;
    s.verseOffset = s.offset;
  }
}

void XMLCALL onEnd(void* userData, const XML_Char* name) {
  auto& s = *static_cast<Scanner*>(userData);
  s.scope.leaveElement(name);
  if (s.headingDepth > 0) s.headingDepth--;
  if (s.depth == 0) return;
  s.depth--;
  if (s.depth > 0 || s.verse == 0 || s.done) return;
  if (s.range) {
    if (s.targetVerse > 0 && s.verse >= s.targetVerse) {
      s.range->start = s.lastTextEnd;
      s.targetVerse = 0;
    }
    if (s.lastVerse > 0 && s.verse > s.lastVerse) {
      s.range->end = s.lastTextEnd;
      s.stop();
    } else {
      s.lastSeen = s.verse;
    }
    return;
  }
  if (s.byVerse) {
    if (s.verse > s.targetVerse) {
      s.stop();
      return;
    }
  }
  s.found = s.verse;
  s.foundOffset = s.verseOffset;
  // No text of the verse before came between the offset and this one, or the scan would have stopped.
  if (s.byVerse ? s.verse == s.targetVerse : s.verseOffset > s.targetOffset) s.stop();
}

void XMLCALL onText(void* userData, const XML_Char* text, const int len) {
  auto& s = *static_cast<Scanner*>(userData);
  if (!s.scope.counts() || s.done) return;
  const auto* ptr = reinterpret_cast<const unsigned char*>(text);
  const auto* const end = ptr + len;
  if (s.depth == 0) {
    if (s.range && s.headingDepth == 0) {
      while (ptr < end) {
        const uint32_t cp = utf8NextCodepoint(&ptr);
        s.offset++;
        if (!isSpace(cp)) s.lastTextEnd = s.offset;
      }
      return;
    }
    if (s.byVerse || s.headingDepth > 0) {
      s.offset += VisibleTextUtils::countCodepoints(text, len);
      return;
    }
    while (ptr < end) {
      const uint32_t cp = utf8NextCodepoint(&ptr);
      if (s.offset++ >= s.targetOffset && !isSpace(cp)) {
        s.stop();
        return;
      }
    }
    return;
  }
  while (ptr < end) {
    const uint32_t cp = utf8NextCodepoint(&ptr);
    if (cp >= '0' && cp <= '9' && s.verse <= MAX_VERSE) {
      if (s.verse == 0) s.verseOffset = s.offset;
      s.verse = s.verse * 10 + static_cast<int>(cp - '0');
    }
    s.offset++;
  }
}

void XMLCALL onDefault(void* userData, const XML_Char* text, const int len) {
  const auto value = VisibleTextUtils::entityText(text, len);
  if (!value.empty()) onText(userData, value.data(), static_cast<int>(value.size()));
}

void scan(const std::string& htmlPath, Scanner& scanner) {
  HalFile file;
  if (!Storage.openFileForRead("VTO", htmlPath, file)) return;
  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) {
    LOG_ERR("VTO", "OOM: XML parser");
    return;
  }
  scanner.parser = parser;
  XML_SetUserData(parser, &scanner);
  XML_SetElementHandler(parser, onStart, onEnd);
  XML_SetCharacterDataHandler(parser, onText);
  XML_SetDefaultHandlerExpand(parser, onDefault);
  while (!scanner.done && file.available() > 0) {
    void* const buffer = XML_GetBuffer(parser, READ_SIZE);
    const int len = buffer ? static_cast<int>(file.read(buffer, READ_SIZE)) : 0;
    if (len <= 0 || XML_ParseBuffer(parser, len, file.available() == 0) != XML_STATUS_OK) break;
  }
  destroyXmlParser(parser);
}

}  // namespace

int findVerseAtTextOffset(const std::string& htmlPath, const uint32_t offset) {
  Scanner scanner;
  scanner.targetOffset = offset;
  scan(htmlPath, scanner);
  return scanner.found;
}

std::optional<uint32_t> findVerseTextOffset(const std::string& htmlPath, const int verse) {
  Scanner scanner;
  scanner.byVerse = true;
  scanner.targetVerse = verse;
  scan(htmlPath, scanner);
  return scanner.found > 0 ? std::optional<uint32_t>(scanner.foundOffset) : std::nullopt;
}

VerseRange findVerseRange(const std::string& htmlPath, const int firstVerse, const int lastVerse) {
  VerseRange range;
  if (firstVerse == 0 && lastVerse == 0) return range;
  Scanner scanner;
  scanner.range = &range;
  scanner.targetVerse = firstVerse;
  scanner.lastVerse = lastVerse;
  scan(htmlPath, scanner);
  // The chapter ends before the first verse, so nothing of it belongs to the range.
  if (scanner.targetVerse > 0 && scanner.verse > 0) range.start = scanner.offset;
  const bool cut = range.end != UINT32_MAX;
  const int first = std::max(firstVerse, 1);
  const int last = cut ? lastVerse : scanner.lastSeen;
  if ((first > 1 || cut) && first <= last) {
    range.verses = std::to_string(first);
    if (last > first) range.verses += "\xE2\x80\x93" + std::to_string(last);
  }
  return range;
}

#endif  // CROSSPOINT_BIBLE
