#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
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
// During a reading of the plan, rows that would leave it or sync its place are left out, and
// bookmarks, whose page matching needs the whole chapter's layout.
size_t selectMenuRows(MenuRows offered, size_t versionCount, MenuRow* out, bool inPlan = false);

// Actions that need the chapter's layout in memory. The end-of-book screen has none,
// and sync runs there without it.
bool needsLayout(MenuRow row, bool atEndOfBook = false);

inline constexpr size_t MAX_VERSIONS = 8;

struct Version {
  std::string path;
  std::string id;
  std::string title;
};

// True for a file name in a Bible folder that may be a Bible.
bool isVersionFileName(std::string_view name);
// The path of a file in the Bible folder, spelled as `folderName` is on the card so that
// it matches the path Browse Files uses.
std::string versionPath(std::string_view folderName, std::string_view fileName);
// Keeps the first path for each id, sorts by id, and keeps MAX_VERSIONS.
// The version whose path or id is `keep` is never dropped by the cap.
void arrangeVersions(std::vector<Version>& versions, std::string_view keep = {});
// Position of `id`, or 0 when it is absent, or -1 for an empty list.
int chooseVersion(const std::vector<Version>& versions, std::string_view id);
std::string versionLabel(const Version& version);

// The verse a switch carried over, reused until the reader moves and clears it. It is
// not tied to a page, so it survives a reflow.
struct CarriedVerse {
  int verse = 0;  // 0: start of the chapter
  int spine = -1;
  bool holds(const int atSpine) const { return verse > 0 && spine == atSpine; }
};

// A bookmark or the start of a page. Without `offset`, a bookmark's place is known only by `progress`.
struct PagePlace {
  int spine = -1;
  int page = 0;
  int pageCount = 0;
  std::optional<uint32_t> offset;  // of the first character, within the chapter
  float progress = 0.0f;           // of the whole Bible
};

// True when the bookmark is on this page and no other. `next` is where the next page starts, or
// where this one ends when that is not laid out yet; empty on the chapter's last page. `progressStart` and
// `progressEnd` are the page's share of the Bible.
bool bookmarkOnPage(const PagePlace& bookmark, const PagePlace& page, std::optional<uint32_t> next, float progressStart,
                    float progressEnd);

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
