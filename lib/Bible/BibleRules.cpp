#include "BibleRules.h"

#include <FsHelpers.h>

#include <algorithm>
#include <utility>

#include "BibleIndex.h"

namespace bible {

size_t selectMenuRows(const MenuRows offered, const size_t versionCount, MenuRow* out, const bool inPlan) {
  MenuRows rows = static_cast<MenuRows>(offered | rowBit(MenuRow::VerseNumbers));
  rows = static_cast<MenuRows>(rows & ~rowBit(MenuRow::Version));
  if (versionCount >= 2) rows = static_cast<MenuRows>(rows | rowBit(MenuRow::Version));
  if (inPlan) {
    const int left = rowBit(MenuRow::ToggleBookmark) | rowBit(MenuRow::Bookmarks) | rowBit(MenuRow::ViewClippings) |
                     rowBit(MenuRow::Sync);
    rows = static_cast<MenuRows>(rows & ~left);
  }
  size_t count = 0;
  for (int i = 0; i < static_cast<int>(MenuRow::Count); ++i) {
    const auto row = static_cast<MenuRow>(i);
    if (rows & rowBit(row)) out[count++] = row;
  }
  return count;
}

bool needsLayout(const MenuRow row, const bool atEndOfBook) {
  switch (row) {
    case MenuRow::ToggleBookmark:
    case MenuRow::LookUp:
    case MenuRow::CreateClipping:
      return true;
    case MenuRow::Sync:
      return !atEndOfBook;
    case MenuRow::GoToChapter:
    case MenuRow::Version:
    case MenuRow::VerseNumbers:
    case MenuRow::TextSettings:
    case MenuRow::Bookmarks:
    case MenuRow::ViewClippings:
    case MenuRow::Orientation:
    case MenuRow::NightMode:
    case MenuRow::Bluetooth:
    case MenuRow::GoHome:
    case MenuRow::Count:
      return false;
  }
  return false;
}

bool bookmarkOnPage(const PagePlace& bookmark, const PagePlace& page, const std::optional<uint32_t> next,
                    const float progressStart, const float progressEnd) {
  if (bookmark.spine != page.spine) return false;
  if (bookmark.offset && page.offset) {
    if (*bookmark.offset == *page.offset) return true;
    const bool last = page.page + 1 >= page.pageCount;
    return *bookmark.offset > *page.offset && (next ? *bookmark.offset < *next : last);
  }
  if (bookmark.page == page.page && bookmark.pageCount == page.pageCount) return true;
  return bookmark.progress >= progressStart && bookmark.progress < progressEnd;
}

bool isVersionFileName(const std::string_view name) {
  return !name.empty() && name.front() != '.' && FsHelpers::hasEpubExtension(name);
}

std::string versionPath(const std::string_view folderName, const std::string_view fileName) {
  std::string path = "/";
  path += folderName;
  if (folderName.find('/') != std::string_view::npos || !isBibleFolder(path)) path = FOLDER;
  path += '/';
  path += fileName;
  return path;
}

void arrangeVersions(std::vector<Version>& versions, const std::string_view keep) {
  std::sort(versions.begin(), versions.end(), [](const Version& a, const Version& b) {
    if (a.id != b.id) {
      if (FsHelpers::naturalLess(a.id, b.id)) return true;
      if (FsHelpers::naturalLess(b.id, a.id)) return false;
      return a.id < b.id;
    }
    if (FsHelpers::naturalLess(a.path, b.path)) return true;
    if (FsHelpers::naturalLess(b.path, a.path)) return false;
    return a.path < b.path;
  });
  versions.erase(
      std::unique(versions.begin(), versions.end(), [](const Version& a, const Version& b) { return a.id == b.id; }),
      versions.end());
  if (versions.size() <= MAX_VERSIONS) return;
  const auto kept = std::find_if(versions.begin() + MAX_VERSIONS, versions.end(),
                                 [keep](const Version& v) { return v.path == keep || v.id == keep; });
  if (kept != versions.end()) versions[MAX_VERSIONS - 1] = std::move(*kept);
  versions.resize(MAX_VERSIONS);
}

int chooseVersion(const std::vector<Version>& versions, const std::string_view id) {
  if (versions.empty()) return -1;
  for (size_t i = 0; i < versions.size(); ++i) {
    if (versions[i].id == id) return static_cast<int>(i);
  }
  return 0;
}

std::string versionLabel(const Version& version) { return version.id + " \xC2\xB7 " + version.title; }

}  // namespace bible
