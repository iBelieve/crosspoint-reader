#if CROSSPOINT_BIBLE

#include "DevotionalReaderHooks.h"

#include <BlePageTurner.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PersistableStore.h>

#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "DevotionalCalendarActivity.h"
#include "DevotionalReaderState.h"
#include "activities/bible/BibleStore.h"
#include "activities/reader/EpubReaderActivity.h"
#include "sync/ReadingSessionLog.h"
#include "sync/SyncEngine.h"

namespace {
constexpr char STATE_PATH[] = "/.crosspoint/devotional.json";
constexpr int STATE_VERSION = 1;

bool todayRequested = false;

// The date of the last jump to today's entry, so waking or syncing later that day keeps the place.
bool openedOn(const char* date) {
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(STATE_PATH, doc)) return false;
  return doc["opened"] == date;
}

void saveOpened(const char* date) {
  JsonDocument doc;
  doc["version"] = STATE_VERSION;
  doc["opened"] = date;
  if (!PersistableStoreBase::writeDocToFile(STATE_PATH, doc)) LOG_ERR("DEVO", "Could not save %s", STATE_PATH);
}
}  // namespace

bool devotionalReader::installed() { return Storage.exists(devotional::PATH); }

std::string devotionalReader::path() {
  char name[sizeof(devotional::PATH)] = "";
  if (auto file = Storage.open(devotional::PATH)) file.getName(name, sizeof(name));
  std::string found = std::string("/") + name;
  return devotional::isDevotionalPath(found) ? found : devotional::PATH;
}

void devotionalReader::openToday() { todayRequested = true; }

devotional::Entry EpubReaderActivity::devotionalToday() {
  DevotionalReaderState& state = *devotionalState;
  bool fromChip = false;
  const auto now = static_cast<time_t>(readingSessionLog::clockNow(&fromChip));
  tm local{};
  // After a flat battery the chip has no time, and the fallback would pass an old day off as today.
  if ((!fromChip && halClock.isAvailable()) || now <= 0 || !localtime_r(&now, &local)) return {};
  const devotional::Date read = devotional::readingDate(local);
  state.year = read.year;
  state.today = read.day;
  return state.days.entryFor(state.today);
}

void EpubReaderActivity::loadDevotional() {
  const bool fromHome = std::exchange(todayRequested, false);
  if (!devotional::isDevotionalPath(bookPath)) return;
  auto loaded = makeUniqueNoThrow<DevotionalReaderState>();
  if (!loaded) {
    LOG_ERR("DEVO", "OOM: devotional state");
    return;
  }
  const unsigned long started = millis();
  const int count = epub->getSpineItemsCount();
  for (int i = 0; i < count; ++i) loaded->days.add(i, epub->getSpineItem(i).href);
  LOG_INF("DEVO", "Read %d file names in %lu ms", count, millis() - started);
  devotionalState = std::move(loaded);
  DevotionalReaderState& state = *devotionalState;
  if (state.days.empty()) {
    LOG_ERR("DEVO", "No day-MM-DD files in %s", bookPath.c_str());
    return;
  }

  const devotional::Entry today = devotionalToday();
  if (state.year == 0) {
    LOG_ERR("DEVO", "The clock is not set");
    return;
  }

  char date[32];
  snprintf(date, sizeof(date), "%04d-%02d-%02d", state.year, state.today.month, state.today.day);
  const bool openedToday = openedOn(date);
  const int target = devotional::openingSpine(currentSpineIndex, today, openedToday, fromHome);
  if (!openedToday) state.openedDate = date;
  if (target < 0) return;
  clearDeferredReposition();
  currentSpineIndex = target;
  cachedSpineIndex = target;
  nextPageNumber = 0;
  fallbackSpineIndex = -1;
  // A way back to a link followed on another day would hide Back's usual action.
  const std::string links = epub->getCachePath() + "/links.bin";
  if (Storage.exists(links.c_str())) Storage.remove(links.c_str());
  LOG_INF("DEVO", "Opened %s at spine %d", date, target);
}

void EpubReaderActivity::noteDevotionalShown() {
  DevotionalReaderState& state = *devotionalState;
  if (state.shown || !pageRendered.load(std::memory_order_acquire)) return;
  state.shown = true;
  if (!state.openedDate.empty()) saveOpened(state.openedDate.c_str());
  if (!state.days.empty() && state.year != 0) return;
  clippingMessage = state.days.empty() ? StrId::STR_DEVOTIONAL_NO_DAYS : StrId::STR_DEVOTIONAL_NO_CLOCK;
  showClippingMessage = true;
  clippingMessageTime = millis();
  requestUpdate();
}

void EpubReaderActivity::saveDevotional() {
  if (!devotionalState) return;
  if (devotionalState->moved) bibleStore::noteMoved(devotional::SYNC_ID, bookPath, devotionalState->movedAt);
  devotionalState->moved = false;
}

void EpubReaderActivity::saveFirstDevotionalMove() {
  DevotionalReaderState& state = *devotionalState;
  if (state.firstMoveSaved || !state.moved || !state.moveDrawn) return;
  state.firstMoveSaved = true;
  bibleStore::noteMoved(devotional::SYNC_ID, bookPath, state.movedAt);
}

void EpubReaderActivity::notePlaceMove(const bool counted) {
  if (bibleState) {
    noteBibleMove(counted);
  } else if (devotionalState) {
    readerSession.jumped();  // a page turn reports itself afterwards
    devotionalState->moveDrawn = false;
    devotionalState->moved = true;
    devotionalState->movedAt = readingSessionLog::clockNow();
  }
}

bool EpubReaderActivity::skipDevotionalDay(const int amount) {
  if (!section) return false;
  RenderLock lock;
  const int target = devotional::skipDay(devotionalState->days, devotionalState->year, currentSpineIndex,
                                         section->currentPage == 0, amount);
  if (target < 0) return false;
  bleturner::acknowledgeLinkNote();
  clearDeferredReposition();
  bookFinished = false;
  if (target == currentSpineIndex) {
    section->currentPage = 0;
  } else {
    currentSpineIndex = target;
    nextPageNumber = 0;
    section.reset();
  }
  notePlaceMove(false);
  return true;
}

// The calendar frees the page layout, which most actions in the menu opened from it need.
bool EpubReaderActivity::deferDevotionalAction(const EpubReaderMenuActivity::MenuAction action) {
  if (!devotionalState || action == EpubReaderMenuActivity::MenuAction::GO_HOME || isAtEndOfBook()) return false;
  RenderLock lock;
  if (section) return false;
  devotionalState->drawn = false;
  devotionalState->deferredAction = static_cast<int>(action);
  requestUpdate();
  return true;
}

bool EpubReaderActivity::runDeferredDevotionalAction() {
  if (devotionalState->deferredAction < 0 || !devotionalState->drawn) return false;
  {
    RenderLock lock;
    if (!section) return false;
  }
  onReaderMenuConfirm(
      static_cast<EpubReaderMenuActivity::MenuAction>(std::exchange(devotionalState->deferredAction, -1)));
  return true;
}

void EpubReaderActivity::openDevotionalCalendar() {
  devotionalState->deferredAction = -1;
  devotionalToday();  // the date may have changed since the book opened
  auto calendar = makeUniqueNoThrow<DevotionalCalendarActivity>(renderer, mappedInput, *devotionalState,
                                                                devotionalState->days.dayAt(currentSpineIndex));
  if (!calendar) {
    LOG_ERR("DEVO", "OOM: calendar");
    return;
  }
  pauseForBibleScreen();
  {
    RenderLock lock;
    releaseLayoutForBible();
  }
  startActivityForResult(std::move(calendar), [this](const ActivityResult& result) {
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
    notePlaceMove(false);
    requestUpdate();
  });
}

#endif  // CROSSPOINT_BIBLE
