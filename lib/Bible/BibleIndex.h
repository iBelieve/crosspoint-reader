#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The index inside a Bible EPUB and the rules built on it. See docs/bible-format.md.
namespace bible {

inline constexpr char FOLDER[] = "/Bibles";
inline constexpr char LEGACY_FOLDER[] = "/Bible";
inline constexpr char INDEX_ENTRY[] = "META-INF/crosspoint-bible.txt";
inline constexpr size_t MAX_INDEX_BYTES = 8192;
inline constexpr size_t MAX_BOOKS = 100;
inline constexpr int MAX_CHAPTERS = 200;
inline constexpr size_t MAX_ID_BYTES = 12;
inline constexpr size_t MAX_TITLE_BYTES = 64;

// True for a path inside the top-level /Bibles folder, or the older /Bible folder, in any letter case.
bool isBiblePath(std::string_view path);
// True for /Bibles or /Bible, or a folder inside either.
bool isBibleFolder(std::string_view folder);

struct Book {
  char code[4] = {};
  uint8_t chapters = 0;
  uint8_t group = 0;
  uint16_t firstSpine = 0;
  uint16_t nameAt = 0;
  uint16_t chapterNameAt = 0;
};

struct Group {
  uint16_t nameAt = 0;  // 0: books before the first group line
  uint8_t firstBook = 0;
};

// A place in one index. book is a position in its book list; chapter counts from 1.
struct Chapter {
  int book = 0;
  int chapter = 1;
  bool operator==(const Chapter&) const = default;
};

enum class IndexStatus : uint8_t { Ok, TooLarge, NotAnIndex, UnknownVersion, Malformed };
const char* indexStatusName(IndexStatus status);

class Index {
 public:
  // Leaves the index empty unless Ok is returned.
  IndexStatus parse(std::string_view text);

  const char* id() const { return strings.data() + idAt; }
  const char* title() const { return strings.data() + titleAt; }
  int bookCount() const { return static_cast<int>(books.size()); }
  int groupCount() const { return static_cast<int>(groups.size()); }
  int chapterCount() const { return totalChapters; }

  const Book& book(int index) const { return books[index]; }
  const char* code(int index) const { return books[index].code; }
  const char* name(int index) const { return strings.data() + books[index].nameAt; }
  int chapters(int index) const { return books[index].chapters; }
  int groupOf(int index) const { return books[index].group; }
  const char* groupName(int group) const { return strings.data() + groups[group].nameAt; }
  int firstBookOf(int group) const { return groups[group].firstBook; }

  // -1 when the index has no such book.
  int findBook(std::string_view code) const;
  int spineIndex(Chapter at) const { return books[at.book].firstSpine + at.chapter - 1; }
  // Out-of-range values, such as the end-of-book position, clamp to the nearest chapter.
  Chapter chapterAt(int spine) const;
  // "Psalm 23"
  std::string reference(Chapter at) const;

 private:
  void clear();
  uint16_t store(std::string_view text);
  bool parseLine(const std::string_view* fields, size_t count);

  std::string strings = std::string(1, '\0');
  std::vector<Book> books;
  std::vector<Group> groups;
  uint16_t idAt = 0;
  uint16_t titleAt = 0;
  uint16_t totalChapters = 0;
  uint16_t pendingGroupAt = 0;
};

// Picker movement. Both ends wrap.
int stepBook(const Index& index, int book, int delta);
// The first book of the next or previous group.
int stepGroup(const Index& index, int book, int delta);
// A step past either end stops there; a step from the end itself wraps.
int stepChapter(int chapter, int delta, int count);

// The chapter a book's grid opens on.
inline int initialChapter(const Chapter current, const int book) { return book == current.book ? current.chapter : 1; }
inline constexpr int COARSE_CHAPTER_STEP = 5;
inline int gridColumns(const bool landscape) { return landscape ? 10 : 5; }
// The first grid row to show so that `chapter` stays visible.
int gridTopRow(int top, int chapter, int columns, int visibleRows, int count);

enum class Match : uint8_t { Same, LastChapter, OtherBook };
struct Target {
  Chapter at;
  Match match = Match::Same;
};
// Where `at` in `from` lands in `to`.
Target resolveTarget(const Index& from, Chapter at, const Index& to);

}  // namespace bible
