#pragma once
#include <functional>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/CoverGridHomeUi.h"
#include "util/ButtonNavigator.h"

struct Rect;

class HomeActivity final : public Activity {
  std::unique_ptr<CoverGridHomeUi> coverGridUi;
  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  bool recentsLoading = false;
  bool recentsLoaded = false;
  bool firstRenderDone = false;
  // Shows the OPDS item. NetworkModeSelectionActivity lists OPDS when Home does not.
  bool hasOpdsServers = false;
#if CROSSPOINT_BIBLE
  bool hasDevotional = false;
#endif
  bool hasContinueReading = false;
  int continueReadingProgress = -1;
  bool coverRendered = false;      // Track if cover has been rendered once
  bool coverBufferStored = false;  // Track if cover buffer is stored
  uint8_t* coverBuffer = nullptr;  // HomeActivity's own buffer for cover image
  size_t coverBufferSize = 0;      // Bytes allocated to coverBuffer
  // Output polarity the snapshot was taken in (night mode stores images pre-inverted).
  bool coverBufferInverted = false;
  // Logical rect last passed to drawRecentBookCover. The cover snapshot only
  // needs to cover this region, not the entire framebuffer, so we cache the
  // tile instead of all 48 KB. Set in render() before the call.
  int coverRectX = 0;
  int coverRectY = 0;
  int coverRectW = 0;
  int coverRectH = 0;
  std::vector<RecentBook> recentBooks;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  // Convert HomeMenuItem to menu index (used in onEnter)
  int menuItemToIndex(HomeMenuItem item, bool showOpds) const {
    int i = 0;
    if (item == HomeMenuItem::LIBRARY) return i;
    ++i;
#if CROSSPOINT_BIBLE
    if (item == HomeMenuItem::BIBLE) return i;
    ++i;
    if (hasDevotional && item == HomeMenuItem::DEVOTIONAL) return i;
    if (hasDevotional) ++i;
#endif
#if CROSSPOINT_FLASHCARDS
    if (item == HomeMenuItem::FLASHCARDS) return i;
    ++i;
#endif
    if (showOpds && item == HomeMenuItem::OPDS_BROWSER) return i;
    if (showOpds) ++i;
    // File Transfer also opens the OPDS browser, so it returns there when Home has no OPDS item.
    if (item == HomeMenuItem::FILE_TRANSFER || item == HomeMenuItem::OPDS_BROWSER) return i;
    ++i;
    if (item == HomeMenuItem::SETTINGS_MENU) return i;
    return 0;
  }

  // Convert menu index to HomeMenuItem (used in loop)
  HomeMenuItem indexToMenuItem(int idx, bool showOpds) const {
    int i = 0;
    if (idx == i++) return HomeMenuItem::LIBRARY;
#if CROSSPOINT_BIBLE
    if (idx == i++) return HomeMenuItem::BIBLE;
    if (hasDevotional && idx == i++) return HomeMenuItem::DEVOTIONAL;
#endif
#if CROSSPOINT_FLASHCARDS
    if (idx == i++) return HomeMenuItem::FLASHCARDS;
#endif
    if (showOpds && idx == i++) return HomeMenuItem::OPDS_BROWSER;
    if (idx == i++) return HomeMenuItem::FILE_TRANSFER;
    if (idx == i) return HomeMenuItem::SETTINGS_MENU;
    return HomeMenuItem::NONE;
  }
  void onRecentBookSelected(const std::string& path);
  void onLibraryOpen();
  void onSettingsOpen();
  void onFileTransferOpen();
  void onOpdsBrowserOpen();

  int getMenuItemCount() const;
  bool storeCoverBuffer();    // Store frame buffer for cover image
  bool restoreCoverBuffer();  // Restore frame buffer from stored cover
  void freeCoverBuffer();     // Free the stored cover buffer
  void loadRecentBooks(int maxBooks);
  // Returns whether a cover-grid book's cover changed (made, or found missing).
  bool loadRecentCovers(int coverHeight);
  void fillCoverGridFromLibrary();
  void resolveGridCoverPaths();
  void loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect);

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
};
