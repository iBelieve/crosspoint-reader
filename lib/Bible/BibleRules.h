#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Rules for the Bible menu, the installed versions, verse numbers, and the sleep cover.
namespace bible {

// In menu order.
enum class MenuRow : uint8_t {
  GoToChapter,
  Version,
  VerseNumbers,
  TextSettings,
  ToggleBookmark,
  Bookmarks,
  LookUp,
  CreateClipping,
  ViewClippings,
  Orientation,
  NightMode,
  Bluetooth,
  Sync,
  GoHome,
  Count,
};

using MenuRows = uint16_t;
constexpr MenuRows rowBit(const MenuRow row) { return static_cast<MenuRows>(1u << static_cast<unsigned>(row)); }

// Writes the rows to show, in order, and returns how many. `offered` holds the rows the
// stock reader menu offers; the Bible's own rows are added.
size_t selectMenuRows(MenuRows offered, size_t versionCount, MenuRow* out);

// Actions that need the chapter's layout in memory.
bool needsLayout(MenuRow row);

inline constexpr size_t MAX_VERSIONS = 8;

struct Version {
  std::string path;
  std::string id;
  std::string title;
};

// True for a file name in /Bible that may be a Bible.
bool isVersionFileName(std::string_view name);
// Keeps the first file by name for each id, sorts by id, and keeps MAX_VERSIONS.
// `keepPath`, when listed, is never dropped by the cap.
void arrangeVersions(std::vector<Version>& versions, std::string_view keepPath = {});
// Position of `id`, or 0 when it is absent, or -1 for an empty list.
int chooseVersion(const std::vector<Version>& versions, std::string_view id);
std::string versionLabel(const Version& version);

// The verse a switch carried over, reused until the reader moves.
struct CarriedVerse {
  int verse = 0;  // 0: start of the chapter
  int spine = -1;
  int page = -1;  // -1 until the page is drawn
  void landed(int atSpine, int atPage) {
    if (verse > 0 && page < 0) {
      spine = atSpine;
      page = atPage;
    }
  }
  bool holds(const int atSpine, const int atPage) const { return verse > 0 && spine == atSpine && page == atPage; }
};

// Which recent book supplies the sleep cover. -1 keeps `openPath`.
// `available(i)` says whether recent book i can be used.
template <typename Available>
int sleepCoverChoice(const bool openIsBible, const bool fromReader, const int count, Available available) {
  if (!openIsBible || fromReader) return -1;
  for (int i = 0; i < count; ++i) {
    if (available(i)) return i;
  }
  return -1;
}

}  // namespace bible
