#if CROSSPOINT_BIBLE

#include <Epub/Page.h>
#include <I18n.h>
#include <KOReaderCredentialStore.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "BibleLibrary.h"
#include "BiblePickerActivity.h"
#include "BibleReaderState.h"
#include "BibleStore.h"
#include "ClippingStore.h"
#include "CrossPointSettings.h"
#include "SettingLabels.h"
#include "activities/reader/EpubReaderActivity.h"
#include "components/UITheme.h"
#include "sync/ReadingSessionLog.h"
#include "sync/SyncEngine.h"

namespace fui = freeink::ui;
using Action = EpubReaderMenuActivity::MenuAction;
using bible::MenuRow;

namespace {
struct RowAction {
  MenuRow row;
  Action action;
};
constexpr RowAction ROW_ACTIONS[] = {
    {MenuRow::GoToChapter, Action::SELECT_CHAPTER},
    {MenuRow::Version, Action::BIBLE_VERSION},
    {MenuRow::VerseNumbers, Action::BIBLE_VERSE_NUMBERS},
    {MenuRow::TextSettings, Action::TEXT_SETTINGS},
    {MenuRow::ToggleBookmark, Action::TOGGLE_BOOKMARK},
    {MenuRow::Bookmarks, Action::BOOKMARKS},
    {MenuRow::LookUp, Action::DICTIONARY},
    {MenuRow::CreateClipping, Action::SAVE_CLIPPING},
    {MenuRow::ViewClippings, Action::VIEW_CLIPPINGS},
    {MenuRow::Orientation, Action::ROTATE_SCREEN},
    {MenuRow::NightMode, Action::NIGHT_MODE},
    {MenuRow::Bluetooth, Action::BLUETOOTH},
    {MenuRow::Sync, Action::SYNC},
    {MenuRow::GoHome, Action::GO_HOME},
};
static_assert(std::size(ROW_ACTIONS) == static_cast<size_t>(MenuRow::Count));

MenuRow rowOf(const Action action) {
  for (const auto& entry : ROW_ACTIONS) {
    if (entry.action == action) return entry.row;
  }
  return MenuRow::Count;
}

Action actionOf(const MenuRow row) {
  for (const auto& entry : ROW_ACTIONS) {
    if (entry.row == row) return entry.action;
  }
  return Action::SELECT_CHAPTER;
}

// A version switch on its way from one reader to the next.
struct PendingSwitch {
  std::string path;
  int spine = 0;
  int verse = 0;
  bool keepVerse = false;
};
PendingSwitch pendingSwitch;
}  // namespace

void EpubReaderMenuActivity::setBible(BibleReaderState& state, const int spineIndex) {
  bibleState = &state;
  bibleSpine = spineIndex;
  bible::MenuRows offered = 0;
  StrId labels[static_cast<size_t>(MenuRow::Count)] = {};
  for (const auto& item : menuItems) {
    const MenuRow row = rowOf(item.action);
    if (row == MenuRow::Count) continue;
    offered |= bible::rowBit(row);
    labels[static_cast<size_t>(row)] = item.labelId;
  }
  labels[static_cast<size_t>(MenuRow::GoToChapter)] = state.inPlan ? StrId::STR_PLAN : StrId::STR_BIBLE_GO_TO_CHAPTER;
  labels[static_cast<size_t>(MenuRow::Version)] = StrId::STR_BIBLE_VERSION;
  labels[static_cast<size_t>(MenuRow::VerseNumbers)] = StrId::STR_BIBLE_VERSE_NUMBERS;
  MenuRow rows[static_cast<size_t>(MenuRow::Count)];
  const size_t count = bible::selectMenuRows(offered, state.versions.size(), rows, state.inPlan);
  menuItems.clear();
  for (size_t i = 0; i < count; ++i) menuItems.push_back({actionOf(rows[i]), labels[static_cast<size_t>(rows[i])]});
  buildMenuRowItems();
}

void EpubReaderMenuActivity::buildBibleScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  for (size_t i = 0; i < menuItems.size(); i++) {
    switch (menuItems[i].action) {
      case MenuAction::BIBLE_VERSION:
        menuRowItems[i].value = bibleState->index.id();
        break;
      case MenuAction::BIBLE_VERSE_NUMBERS:
        GUI.setCheckboxRow(menuRowItems[i], bibleStore::state().verseNumbers);
        break;
      case MenuAction::ROTATE_SCREEN:
        menuRowItems[i].value = I18N.get(ORIENTATION_IDS[pendingOrientation]);
        break;
      case MenuAction::NIGHT_MODE:
        GUI.setCheckboxRow(menuRowItems[i], SETTINGS.screenInverted);
        break;
      case MenuAction::BLUETOOTH:
        GUI.setCheckboxRow(menuRowItems[i], SETTINGS.ble.enabled);
        break;
      default:
        break;
    }
  }
  fui::ListProps props = makeListProps();
  props.items = menuRowItems;
  props.count = static_cast<uint16_t>(menuItems.size());
  props.action = ACTION_ROW;
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

bool EpubReaderMenuActivity::handleBibleAction(const MenuAction action) {
  if (action == MenuAction::BIBLE_VERSION) {
    chooseBibleVersion();
    return true;
  }
  if (action == MenuAction::BIBLE_VERSE_NUMBERS) {
    bibleStore::setVerseNumbers(!bibleStore::state().verseNumbers);
    requestUpdate();
    return true;
  }
  return false;
}

void EpubReaderMenuActivity::chooseBibleVersion() {
  const auto& versions = bibleState->versions;
  std::vector<std::string> labels;
  labels.reserve(versions.size());
  for (const auto& version : versions) labels.push_back(bible::versionLabel(version));
  optionPopup.show(StrId::STR_BIBLE_VERSION, std::move(labels), bible::chooseVersion(versions, bibleState->index.id()),
                   [this](const int choice) { switchBibleVersion(choice); });
  requestUpdate();
}

void EpubReaderMenuActivity::switchBibleVersion(const int choice) {
  const auto& versions = bibleState->versions;
  const bible::Index& from = bibleState->index;
  if (choice < 0 || choice >= static_cast<int>(versions.size()) || versions[choice].id == from.id()) {
    requestUpdate();
    return;
  }
  bible::Index to;
  if (!bibleLibrary::readIndex(versions[choice].path, to)) {
    requestUpdate();
    return;
  }
  const bible::Chapter at = from.chapterAt(bibleSpine);
  const bible::Target target = bible::resolveTarget(from, at, to);
  const PendingSwitch next{versions[choice].path, to.spineIndex(target.at), 0, target.match == bible::Match::Same};
  // Armed only on leaving, so backing out of the prompt leaves nothing behind.
  const auto leave = [this, next] {
    pendingSwitch = next;
    setResult(MenuResult{static_cast<int>(MenuAction::BIBLE_VERSION), pendingOrientation, 0});
    finish();
  };
  if (next.keepVerse) {
    leave();
    return;
  }
  const bool wholeBook = target.match == bible::Match::OtherBook;
  const std::string missing = wholeBook ? std::string(from.name(at.book)) : from.reference(at);
  char message[256];
  snprintf(message, sizeof(message), tr(STR_BIBLE_UNAVAILABLE_PROMPT), to.id(), missing.c_str(),
           to.reference(target.at).c_str());
  const char* options[] = {tr(STR_OPEN), tr(STR_CANCEL)};
  optionPopup.showMessage(wholeBook ? tr(STR_BIBLE_BOOK_UNAVAILABLE) : tr(STR_BIBLE_CHAPTER_UNAVAILABLE), message,
                          options, 2, 0, [this, leave](const int answer) {
                            if (answer == 0) {
                              leave();
                            } else {
                              requestUpdate();
                            }
                          });
  requestUpdate();
}

ReaderRenderSpec EpubReaderActivity::layoutSpec(const uint16_t width, const uint16_t height) const {
  ReaderRenderSpec spec = SETTINGS.readerRenderSpec(width, height);
  if (bibleState) {
    spec.useBibleLayout();
    spec.hideVerseNumbers = bibleState->hideVerses;
    if (planState) spec.excerptSignature = planState->excerpt.signature();
  } else if (devotionalState) {
    spec.useDevotionalLayout();
  }
  return spec;
}

void EpubReaderActivity::loadBible(const bool progressLoaded) {
  PendingSwitch arrival = std::move(pendingSwitch);
  pendingSwitch = {};
  if (!bible::isBiblePath(bookPath)) return;
  auto state = makeUniqueNoThrow<BibleReaderState>();
  if (!state) {
    LOG_ERR("BIBLE", "OOM: Bible state");
    return;
  }
  if (!bibleLibrary::readIndex(bookPath, state->index)) return;
  if (state->index.chapterCount() != epub->getSpineItemsCount()) {
    LOG_ERR("BIBLE", "Index lists %d chapters but %s has %d", state->index.chapterCount(), bookPath.c_str(),
            static_cast<int>(epub->getSpineItemsCount()));
    return;
  }
  const bible::State& saved = bibleStore::state();
  state->hideVerses = !saved.verseNumbers;
  bibleState = std::move(state);

  bibleState->placeCarried = bible::isPlaceFromOtherVersion(saved, bibleState->index);
  if (arrival.path == bookPath) {
    clearDeferredReposition();
    currentSpineIndex = bibleState->index.spineIndex(bibleState->index.chapterAt(arrival.spine));
    cachedSpineIndex = currentSpineIndex;
    nextPageNumber = 0;
    fallbackSpineIndex = -1;
    noteBibleMove(false);  // clears the carried verse, so it comes first
    if (arrival.verse > 0) {
      const Section chapter(epub, currentSpineIndex, renderer);
      pendingOffsetJump = chapter.findVerseOffset(arrival.verse);
      if (pendingOffsetJump) bibleState->carried = {arrival.verse, currentSpineIndex};
    }
  } else if (!progressLoaded) {
    currentSpineIndex = bibleState->index.spineIndex(bible::savedChapter(saved, bibleState->index));
    cachedSpineIndex = currentSpineIndex;
    fallbackSpineIndex = currentSpineIndex;
  } else if (bibleState->placeCarried) {
    // A reading of the plan changed the version, so the Bible's place comes along, as in a switch from the menu.
    // It is not a move for sync, since it was read earlier.
    clearDeferredReposition();
    currentSpineIndex = bibleState->index.spineIndex(bible::savedChapter(saved, bibleState->index));
    cachedSpineIndex = currentSpineIndex;
    nextPageNumber = 0;
  }
  LOG_INF("BIBLE", "Opened %s at spine %d", bibleState->index.id(), currentSpineIndex);
}

void EpubReaderActivity::saveBible() {
  // A version that did not open leaves its switch behind, which must not move a later opening.
  if (pendingSwitch.path == bookPath) pendingSwitch = {};
  if (!bibleState || bibleState->inPlan) return;
  if (pageRendered.load(std::memory_order_acquire)) {
    bibleStore::rememberPlace(bibleState->index, bibleState->index.chapterAt(currentSpineIndex));
  }
  if (bibleState->moved) {
    bibleStore::noteMoved(bibleState->index.id(), bookPath, bibleState->movedAt);
  }
  bibleState->moved = false;
}

void EpubReaderActivity::noteBibleMove(const bool counted) {
  bibleState->moveDrawn = false;
  bibleState->moved = !bibleState->inPlan;
  bibleState->movedAt = readingSessionLog::clockNow();
  bibleState->carried = {};
  if (counted) readerSession.noteTurn(true, true);
}

void EpubReaderActivity::noteBibleDrawn() {
  bibleState->drawn = true;
  bibleState->moveDrawn = true;
}

void EpubReaderActivity::saveFirstBibleMove() {
  if (bibleState->placeCarried && bibleState->moveDrawn) {
    // Once the page shows, or a crash would bring the old chapter back at the next opening.
    RenderLock lock;
    bibleState->placeCarried = false;
    if (!bibleState->inPlan) {
      bibleStore::rememberPlace(bibleState->index, bibleState->index.chapterAt(currentSpineIndex));
    }
  }
  if (bibleState->firstMoveSaved || !bibleState->moved || !bibleState->moveDrawn) return;
  bibleState->firstMoveSaved = true;
  bibleStore::noteMoved(bibleState->index.id(), bookPath, bibleState->movedAt);
}

std::optional<uint32_t> EpubReaderActivity::nextBiblePageOffset() const {
  if ((!bibleState && !devotionalState) || !section) return std::nullopt;
  if (section->currentPage + 1 < section->pageCount) {
    return section->getVisibleTextOffsetForPage(static_cast<uint16_t>(section->currentPage + 1));
  }
  if (!section->isBuilding() && !section->isPartial()) return std::nullopt;
  // The next page is not laid out yet, but it starts no earlier than this one ends.
  const auto page = section->loadPage(section->currentPage);
  if (!page) return std::nullopt;
  for (auto it = page->elements.rbegin(); it != page->elements.rend(); ++it) {
    if ((*it)->getTag() != TAG_PageLine) continue;
    const auto& block = *static_cast<const PageLine&>(**it).getBlock();
    if (block.wordCount() > 0) return block.wordSourceRange(static_cast<uint16_t>(block.wordCount() - 1)).end;
  }
  return std::nullopt;
}

bool EpubReaderActivity::bookmarkOnBiblePage(const BookmarkEntry& bookmark, const CrossPointPosition& page,
                                             const std::optional<uint32_t> next, const float progressStart,
                                             const float progressEnd) {
  const auto offset = [](const bool known, const uint32_t value) {
    return known ? std::optional<uint32_t>(value) : std::nullopt;
  };
  return bible::bookmarkOnPage(
      {bookmark.computedSpineIndex, bookmark.computedChapterProgress, bookmark.computedChapterPageCount,
       offset(bookmark.hasVisibleTextOffset, bookmark.visibleTextOffset), bookmark.percentage},
      {page.spineIndex, page.pageNumber, page.totalPages, offset(page.hasVisibleTextOffset, page.visibleTextOffset)},
      next, progressStart, progressEnd);
}

void EpubReaderActivity::pauseForBibleScreen() {
  pendingManualTurn = 0;
  RenderLock lock;
  readerSession.pause(millis());
}

void EpubReaderActivity::releaseLayoutForBible() {
  if (!section) return;
  rememberCurrentContentOffset();
  cachedSpineIndex = currentSpineIndex;
  cachedChapterTotalPageCount = section->pageCount;
  nextPageNumber = section->currentPage;
  section.reset();
}

void EpubReaderActivity::openBiblePicker() {
  bibleState->deferredAction = -1;  // its chapter never drew, and this may choose another
  const bible::Index& index = bibleState->index;
  auto picker =
      makeUniqueNoThrow<BiblePickerActivity>(renderer, mappedInput, &index, index.chapterAt(currentSpineIndex));
  if (!picker) {
    LOG_ERR("BIBLE", "OOM: Bible picker");
    return;
  }
  pauseForBibleScreen();
  {
    RenderLock lock;
    releaseLayoutForBible();
  }
  startActivityForResult(std::move(picker), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      if (std::holds_alternative<MenuResult>(result.data)) openReaderMenu();
      return;
    }
    RenderLock lock;
    clearDeferredReposition();
    pendingPageJump.reset();
    pendingOffsetJump.reset();
    bookFinished = false;
    currentSpineIndex = std::get<ChapterResult>(result.data).spineIndex;
    nextPageNumber = 0;
    section.reset();
    noteBibleMove(true);
  });
}

void EpubReaderActivity::openBibleMenu() {
  bibleState->deferredAction = -1;
  pauseForBibleScreen();
  if (!bibleState->versionsScanned) {
    bibleState->versions = bibleLibrary::findVersions(bookPath);
    bibleState->versionsScanned = true;
    if (planState) {
      std::erase_if(bibleState->versions, [this](const bible::Version& version) {
        bible::Index other;
        return version.id != bibleState->index.id() &&
               (!bibleLibrary::readIndex(version.path, other) || !planState->guide->isIn(planState->key, other));
      });
    }
  }
  const bible::Index& index = bibleState->index;
  auto menu = makeUniqueNoThrow<EpubReaderMenuActivity>(
      renderer, mappedInput, index.reference(index.chapterAt(currentSpineIndex)), 0, 0, 0, SETTINGS.orientation, false,
      !cachedBookmarks.empty(), CLIPPINGS.hasClippings(), selectedMenuAction);
  if (!menu) {
    LOG_ERR("BIBLE", "OOM: Bible menu");
    return;
  }
  menu->setBible(*bibleState, currentSpineIndex);
  startActivityForResult(std::move(menu), [this](const ActivityResult& result) {
    const auto& chosen = std::get<MenuResult>(result.data);
    if (SETTINGS.orientation != chosen.orientation) applyOrientation(chosen.orientation);
    const bool hide = !bibleStore::state().verseNumbers;
    if (hide != bibleState->hideVerses) {
      // One lock, or a queued repaint could rebuild the chapter with the old setting.
      RenderLock lock;
      releaseLayoutForBible();
      bibleState->hideVerses = hide;
    }
    if (!result.isCancelled) onReaderMenuConfirm(static_cast<Action>(chosen.action));
  });
}

bool EpubReaderActivity::handleBibleAction(const Action action) {
  const MenuRow row = rowOf(action);
  if (row == MenuRow::GoToChapter) {
    if (planState) {
      openPlan(planState->key);
    } else {
      openBiblePicker();
    }
    return true;
  }
  if (row == MenuRow::Version) {
    switchBibleVersion();
    return true;
  }
  if (!bible::needsLayout(row, isAtEndOfBook())) return false;
  RenderLock lock;
  // The end screen sits one past the last chapter, which has no page to bookmark or clip.
  if (isAtEndOfBook()) onReturnFromEndOfBook();
  if (section) return false;
  bibleState->drawn = false;
  bibleState->deferredAction = static_cast<int>(action);
  requestUpdate();
  return true;
}

bool EpubReaderActivity::runDeferredBibleAction() {
  if (!bibleState->drawn) return false;
  {
    RenderLock lock;
    if (!section) return false;
  }
  const auto action = static_cast<Action>(std::exchange(bibleState->deferredAction, -1));
  onReaderMenuConfirm(action);
  return true;
}

void EpubReaderActivity::switchBibleVersion() {
  if (pendingSwitch.path.empty()) return;
  {
    RenderLock lock;
    const int page = chapterPosition().pageIndex;
    const bible::CarriedVerse& carried = bibleState->carried;
    if (!pendingSwitch.keepVerse || isAtEndOfBook()) {
      pendingSwitch.verse = 0;
    } else if (carried.holds(currentSpineIndex)) {
      pendingSwitch.verse = carried.verse;
    } else if (page > 0) {
      const std::optional<uint32_t> offset =
          section ? section->getVisibleTextOffsetForPage(static_cast<uint16_t>(page)) : cachedVisibleTextOffset;
      if (offset) {
        const Section chapter(epub, currentSpineIndex, renderer);
        pendingSwitch.verse = chapter.findVerseAtOffset(*offset);
      }
    }
    // This reader draws no further page, so close the current one's time here.
    readerSession.noteTurn(true, true);
    bool fromChip = false;
    const int64_t epoch = readingSessionLog::clockNow(&fromChip);
    readerSession.onRenderComplete(millis(), epoch, fromChip, getProgressBasisPoints());
  }
  if (planState) carryPlanTo(pendingSwitch.path);
  if (!activityManager.goToReader(pendingSwitch.path)) pendingSwitch = {};
}

void EpubReaderActivity::noteBibleForSleep(CrossPointPosition position) {
  if (planState) return;  // a reading's place is not synced
  saveBible();
  saveDevotional();
  if (!section && !isAtEndOfBook()) {
    const std::optional<uint32_t> offset = pendingOffsetJump                       ? pendingOffsetJump
                                           : cachedSpineIndex == currentSpineIndex ? cachedVisibleTextOffset
                                                                                   : std::nullopt;
    if (offset) {
      position.visibleTextOffset = *offset;
      position.hasVisibleTextOffset = true;
    }
  }
  if (devotionalState) {
    syncEngine::noteSleepBible(epub->getPath(), position, devotional::syncId(devotionalState->year).c_str(),
                               devotionalToday());
  } else {
    syncEngine::noteSleepBible(epub->getPath(), position, bibleState->index.id());
  }
}

#endif  // CROSSPOINT_BIBLE
