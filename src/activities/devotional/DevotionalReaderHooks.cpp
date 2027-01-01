#if CROSSPOINT_BIBLE

#include "DevotionalReaderHooks.h"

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

void devotionalReader::openToday() { todayRequested = true; }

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

  const auto now = static_cast<time_t>(readingSessionLog::clockNow());
  tm local{};
  if (now <= 0 || !localtime_r(&now, &local)) {
    LOG_ERR("DEVO", "The clock is not set");
    return;
  }
  const devotional::Date read = devotional::readingDate(local);
  state.year = read.year;
  state.today = read.day;
  state.todaySpine = state.days.spineFor(state.today);

  char date[32];
  snprintf(date, sizeof(date), "%04d-%02d-%02d", state.year, state.today.month, state.today.day);
  const bool openedToday = openedOn(date);
  const int target = devotional::openingSpine(currentSpineIndex, state.todaySpine, openedToday, fromHome);
  if (!openedToday) saveOpened(date);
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
  if (state.placeKnown || !pageRendered.load(std::memory_order_acquire)) return;
  {
    RenderLock lock;
    state.spine = currentSpineIndex;
    state.page = chapterPosition().pageIndex;
  }
  state.placeKnown = true;
  if (!state.days.empty() && state.year != 0) return;
  clippingMessage = state.days.empty() ? StrId::STR_DEVOTIONAL_NO_DAYS : StrId::STR_DEVOTIONAL_NO_CLOCK;
  showClippingMessage = true;
  clippingMessageTime = millis();
  requestUpdate();
}

void EpubReaderActivity::saveDevotional() {
  if (!devotionalState || !devotionalState->placeKnown) return;
  const int page = chapterPosition().pageIndex;
  if (devotionalState->spine == currentSpineIndex && devotionalState->page == page) return;
  devotionalState->spine = currentSpineIndex;
  devotionalState->page = page;
  bibleStore::noteMoved(devotional::SYNC_ID, bookPath, readingSessionLog::clockNow());
}

void EpubReaderActivity::openDevotionalCalendar() {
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
    requestUpdate();
  });
}

#endif  // CROSSPOINT_BIBLE
