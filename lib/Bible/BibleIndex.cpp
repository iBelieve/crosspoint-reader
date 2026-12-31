#include "BibleIndex.h"

#include <algorithm>
#include <cstring>

namespace bible {

namespace {

constexpr size_t MAX_FIELDS = 5;

// The path from its first named component on, without leading "/" or "./".
std::string_view fromRoot(std::string_view path) {
  while (!path.empty()) {
    const size_t slash = path.find('/');
    const std::string_view name = path.substr(0, slash);
    if (!name.empty() && name != ".") break;
    if (slash == std::string_view::npos) return {};
    path.remove_prefix(slash + 1);
  }
  return path;
}

bool equalsAsciiCase(const std::string_view name, const std::string_view folded) {
  if (name.size() != folded.size()) return false;
  for (size_t i = 0; i < name.size(); ++i) {
    const char c = name[i] >= 'A' && name[i] <= 'Z' ? static_cast<char>(name[i] - 'A' + 'a') : name[i];
    if (c != folded[i]) return false;
  }
  return true;
}

bool isFolderName(const std::string_view name) {
  return equalsAsciiCase(name, "bibles") || equalsAsciiCase(name, "bible");
}

bool isCode(const std::string_view code) {
  return code.size() == 3 && std::all_of(code.begin(), code.end(),
                                         [](const char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
}

// 0 when the text is not a chapter count in range.
int parseChapters(const std::string_view text) {
  if (text.empty() || text.size() > 3) return 0;
  int value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return 0;
    value = value * 10 + (c - '0');
  }
  return value <= MAX_CHAPTERS ? value : 0;
}

bool hasControlByte(const std::string_view text) {
  return std::any_of(text.begin(), text.end(), [](const char c) {
    const auto byte = static_cast<unsigned char>(c);
    return byte < 0x20 || byte == 0x7F;
  });
}

std::string_view nextLine(std::string_view& text) {
  const size_t end = text.find('\n');
  std::string_view line = text.substr(0, end);
  text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  return line;
}

// Returns the number of fields, or MAX_FIELDS + 1 when there are more.
size_t splitFields(std::string_view line, std::string_view* fields) {
  for (size_t count = 0; count < MAX_FIELDS; ++count) {
    const size_t tab = line.find('\t');
    fields[count] = line.substr(0, tab);
    if (tab == std::string_view::npos) return count + 1;
    line.remove_prefix(tab + 1);
  }
  return MAX_FIELDS + 1;
}

int wrap(const int value, const int count) { return ((value % count) + count) % count; }

}  // namespace

bool isBiblePath(const std::string_view path) {
  const std::string_view rest = fromRoot(path);
  const size_t slash = rest.find('/');
  return slash != std::string_view::npos && isFolderName(rest.substr(0, slash));
}

bool isBibleFolder(const std::string_view folder) {
  const std::string_view rest = fromRoot(folder);
  return isFolderName(rest.substr(0, rest.find('/')));
}

const char* indexStatusName(const IndexStatus status) {
  switch (status) {
    case IndexStatus::Ok:
      return "ok";
    case IndexStatus::TooLarge:
      return "too large";
    case IndexStatus::NotAnIndex:
      return "not a Bible index";
    case IndexStatus::UnknownVersion:
      return "unknown version";
    case IndexStatus::Malformed:
      return "malformed";
  }
  return "unknown";
}

void Index::clear() {
  strings.assign(1, '\0');
  books.clear();
  groups.clear();
  idAt = titleAt = totalChapters = pendingGroupAt = 0;
}

uint16_t Index::store(const std::string_view text) {
  const auto at = static_cast<uint16_t>(strings.size());
  strings.append(text);
  strings.push_back('\0');
  return at;
}

IndexStatus Index::parse(std::string_view text) {
  clear();
  if (text.size() > MAX_INDEX_BYTES) return IndexStatus::TooLarge;

  std::string_view fields[MAX_FIELDS];
  if (splitFields(nextLine(text), fields) != 2 || fields[0] != "crosspoint-bible") return IndexStatus::NotAnIndex;
  if (fields[1] != "1") return IndexStatus::UnknownVersion;

  strings.reserve(text.size() + 1);
  while (!text.empty()) {
    const std::string_view line = nextLine(text);
    if (line.empty()) continue;
    const size_t count = splitFields(line, fields);
    if (count > MAX_FIELDS || !parseLine(fields, count)) {
      clear();
      return IndexStatus::Malformed;
    }
  }
  if (idAt == 0 || titleAt == 0 || books.empty()) {
    clear();
    return IndexStatus::Malformed;
  }
  return IndexStatus::Ok;
}

bool Index::parseLine(const std::string_view* fields, const size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (hasControlByte(fields[i])) return false;
  }
  const std::string_view kind = fields[0];
  if (kind == "book") {
    if (count != 5 || books.size() >= MAX_BOOKS) return false;
    const int chapters = parseChapters(fields[2]);
    if (!isCode(fields[1]) || chapters == 0 || fields[3].empty() || fields[4].empty()) return false;
    if (findBook(fields[1]) >= 0) return false;
    if (groups.empty() || pendingGroupAt != 0) {
      groups.push_back({pendingGroupAt, static_cast<uint8_t>(books.size())});
      pendingGroupAt = 0;
    }
    Book book;
    memcpy(book.code, fields[1].data(), 3);
    book.chapters = static_cast<uint8_t>(chapters);
    book.group = static_cast<uint8_t>(groups.size() - 1);
    book.firstSpine = totalChapters;
    book.nameAt = store(fields[3]);
    book.chapterNameAt = fields[4] == fields[3] ? book.nameAt : store(fields[4]);
    books.push_back(book);
    totalChapters = static_cast<uint16_t>(totalChapters + chapters);
    return true;
  }
  if (count != 2) return false;
  const std::string_view value = fields[1];
  if (kind == "notice") return true;
  if (value.empty()) return false;
  if (kind == "group") {
    pendingGroupAt = store(value);
    return true;
  }
  if (kind == "id") {
    if (idAt != 0 || value.size() > MAX_ID_BYTES) return false;
    idAt = store(value);
    return true;
  }
  if (kind == "title") {
    if (titleAt != 0 || value.size() > MAX_TITLE_BYTES) return false;
    titleAt = store(value);
    return true;
  }
  return false;
}

int Index::findBook(const std::string_view code) const {
  for (size_t i = 0; i < books.size(); ++i) {
    if (code == books[i].code) return static_cast<int>(i);
  }
  return -1;
}

Chapter Index::chapterAt(const int spine) const {
  if (books.empty() || spine <= 0) return {};
  const int clamped = std::min<int>(spine, totalChapters - 1);
  const auto after = std::upper_bound(books.begin(), books.end(), clamped,
                                      [](const int value, const Book& book) { return value < book.firstSpine; });
  const int book = static_cast<int>(after - books.begin()) - 1;
  return {book, clamped - books[book].firstSpine + 1};
}

std::string Index::reference(const Chapter at) const {
  std::string text = strings.data() + books[at.book].chapterNameAt;
  text += ' ';
  text += std::to_string(at.chapter);
  return text;
}

int stepBook(const Index& index, const int book, const int delta) { return wrap(book + delta, index.bookCount()); }

int stepGroup(const Index& index, const int book, const int delta) {
  return index.firstBookOf(wrap(index.groupOf(book) + delta, index.groupCount()));
}

int stepChapter(const int chapter, const int delta, const int count) {
  const int next = chapter + delta;
  if (next < 1) return chapter == 1 ? count : 1;
  if (next > count) return chapter == count ? 1 : count;
  return next;
}

int gridTopRow(const int top, const int chapter, const int columns, const int visibleRows, const int count) {
  const int row = (chapter - 1) / columns;
  const int rows = (count + columns - 1) / columns;
  int next = std::min(top, row);
  if (row >= next + visibleRows) next = row - visibleRows + 1;
  return std::clamp(next, 0, std::max(0, rows - visibleRows));
}

Target resolveTarget(const Index& from, const Chapter at, const Index& to) {
  const int same = to.findBook(from.code(at.book));
  if (same >= 0) {
    if (at.chapter <= to.chapters(same)) return {{same, at.chapter}, Match::Same};
    return {{same, to.chapters(same)}, Match::LastChapter};
  }
  for (int book = at.book + 1; book < from.bookCount(); ++book) {
    const int found = to.findBook(from.code(book));
    if (found >= 0) return {{found, 1}, Match::OtherBook};
  }
  for (int book = at.book - 1; book >= 0; --book) {
    const int found = to.findBook(from.code(book));
    if (found >= 0) return {{found, 1}, Match::OtherBook};
  }
  return {{0, 1}, Match::OtherBook};
}

}  // namespace bible
