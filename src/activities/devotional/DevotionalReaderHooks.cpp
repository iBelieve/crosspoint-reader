#if CROSSPOINT_BIBLE

#include "DevotionalReaderHooks.h"

#include <BlePageTurner.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PersistableStore.h>

#include <climits>
#include <cstdio>
#include <ctime>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "DevotionalCalendarActivity.h"
#include "DevotionalReaderState.h"
#include "activities/ActivityManager.h"
#include "activities/bible/BibleStore.h"
#include "activities/reader/EpubReaderActivity.h"
#include "sync/ReadingSessionLog.h"
#include "sync/SyncEngine.h"

namespace {
constexpr char STATE_PATH[] = "/.crosspoint/devotional.json";
constexpr int STATE_VERSION = 1;
constexpr size_t NAME_BUFFER_SIZE = 256;

bool todayRequested = false;

// Where the next year's file opens when the reader moves between two of them.
struct Arrival {
  std::string path;  // empty: none
  bool lastPage = false;
  devotional::Day day;
};
Arrival arrival;

struct Saved {
  std::string opened;  // the date of the last jump to today's entry, so waking later that day keeps the place
  int year = 0;        // of the file last read
};

Saved loadSaved() {
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(STATE_PATH, doc)) return {};
  return {doc["opened"] | "", doc["year"] | 0};
}

void save(const Saved& saved) {
  JsonDocument doc;
  doc["version"] = STATE_VERSION;
  doc["opened"] = saved.opened;
  doc["year"] = saved.year;
  if (!PersistableStoreBase::writeDocToFile(STATE_PATH, doc)) LOG_ERR("DEVO", "Could not save %s", STATE_PATH);
}

// Year 0 when the clock is not set.
devotional::Date dateNow() {
  bool fromChip = false;
  const auto now = static_cast<time_t>(readingSessionLog::clockNow(&fromChip));
  tm local{};
  // After a flat battery the chip has no time, and the fallback would pass an old day off as today.
  if ((!fromChip && halClock.isAvailable()) || now <= 0 || !localtime_r(&now, &local)) return {};
  return devotional::readingDate(local);
}

std::string dateText(const devotional::Date& date) {
  char text[32];
  snprintf(text, sizeof(text), "%04d-%02d-%02d", date.year, date.day.month, date.day.day);
  return text;
}

// The devotionals on the card, spelled as there: sync and bookmarks depend on the spelling.
std::vector<devotional::YearFile> listFiles(const bool onlyFirst = false) {
  std::vector<devotional::YearFile> files;
  if (!Storage.exists(devotional::FOLDER)) return files;
  const auto name = makeUniqueNoThrow<char[]>(NAME_BUFFER_SIZE);
  auto dir = Storage.open(devotional::FOLDER);
  if (!name || !dir || !dir.isDirectory()) return files;
  const std::string folder =
      std::string("/") + std::string(name.get(), dir.getName(name.get(), NAME_BUFFER_SIZE)) + "/";
  dir.rewindDirectory();
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory()) continue;
    file.getName(name.get(), NAME_BUFFER_SIZE);
    const int year = devotional::yearOfFile(name.get());
    if (year == 0) continue;
    files.push_back({year, folder + name.get()});
    if (onlyFirst) break;
  }
  return files;
}
}  // namespace

bool devotionalReader::installed() { return !listFiles(true).empty(); }

std::string devotionalReader::path() {
  const auto files = listFiles();
  int year = dateNow().year;
  if (year == 0) year = loadSaved().year;
  const devotional::YearFile* file = devotional::bestYear(files, year == 0 ? INT_MAX : year);
  return file ? file->path : std::string();
}

std::string devotionalReader::resumePath(const std::string& path) {
  const int year = devotional::yearOfPath(path);
  if (year == 0) return path;
  const devotional::Date today = dateNow();
  if (today.year == 0 || today.year == year || loadSaved().opened == dateText(today)) return path;
  const auto files = listFiles();
  const devotional::YearFile* file = devotional::findYear(files, today.year);
  return file ? file->path : path;
}

void devotionalReader::openToday() { todayRequested = true; }

devotional::Entry EpubReaderActivity::devotionalToday() {
  DevotionalReaderState& state = *devotionalState;
  state.today = dateNow();
  return state.today.year == state.year ? state.days.entryFor(state.today.day) : devotional::Entry{};
}

void EpubReaderActivity::loadDevotional() {
  const bool fromHome = std::exchange(todayRequested, false);
  const Arrival arrived = std::exchange(arrival, {});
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
  loaded->year = devotional::yearOfPath(bookPath);
  loaded->files = listFiles();
  devotionalState = std::move(loaded);
  DevotionalReaderState& state = *devotionalState;
  if (state.days.empty()) {
    LOG_ERR("DEVO", "No day-MM-DD files in %s", bookPath.c_str());
    return;
  }

  const devotional::Entry today = devotionalToday();
  int target = -1;
  if (arrived.path == bookPath) {
    target = arrived.lastPage ? count - 1 : state.days.spineFor(arrived.day);
  } else if (today.start >= 0) {
    const std::string date = dateText(state.today);
    const bool openedToday = loadSaved().opened == date;
    target = devotional::openingSpine(currentSpineIndex, today, openedToday, fromHome);
    if (!openedToday) state.openedDate = date;
  }
  if (target < 0) return;
  clearDeferredReposition();
  currentSpineIndex = target;
  cachedSpineIndex = target;
  nextPageNumber = 0;
  fallbackSpineIndex = -1;
  if (arrived.path == bookPath) {
    if (arrived.lastPage) pendingPageJump = std::numeric_limits<uint16_t>::max();
    notePlaceMove(false);
  }
  // A way back to a link followed on another day would hide Back's usual action.
  const std::string links = epub->getCachePath() + "/links.bin";
  if (Storage.exists(links.c_str())) Storage.remove(links.c_str());
  LOG_INF("DEVO", "Opened %d at spine %d", state.year, target);
}

void EpubReaderActivity::noteDevotionalShown() {
  DevotionalReaderState& state = *devotionalState;
  if (state.shown || !pageRendered.load(std::memory_order_acquire)) return;
  state.shown = true;
  Saved saved = loadSaved();
  if (!state.openedDate.empty() || saved.year != state.year) {
    if (!state.openedDate.empty()) saved.opened = state.openedDate;
    saved.year = state.year;
    save(saved);
  }
  if (state.days.empty()) {
    clippingMessage = StrId::STR_DEVOTIONAL_NO_DAYS;
  } else if (state.today.year == 0) {
    clippingMessage = StrId::STR_DEVOTIONAL_NO_CLOCK;
  } else if (!devotional::findYear(state.files, state.today.year)) {
    clippingMessage = StrId::STR_DEVOTIONAL_NO_YEAR;
  } else {
    return;
  }
  showClippingMessage = true;
  clippingMessageTime = millis();
  requestUpdate();
}

void EpubReaderActivity::saveDevotional() {
  if (!devotionalState) return;
  if (devotionalState->moved)
    bibleStore::noteMoved(devotional::syncId(devotionalState->year), bookPath, devotionalState->movedAt);
  devotionalState->moved = false;
}

void EpubReaderActivity::saveFirstDevotionalMove() {
  DevotionalReaderState& state = *devotionalState;
  if (state.firstMoveSaved || !state.moved || !state.moveDrawn) return;
  state.firstMoveSaved = true;
  bibleStore::noteMoved(devotional::syncId(state.year), bookPath, state.movedAt);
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

bool EpubReaderActivity::openDevotionalYear(const int year, const devotional::Day day, const bool lastPage) {
  const devotional::YearFile* file = devotional::findYear(devotionalState->files, year);
  if (!file) return false;
  arrival = {file->path, lastPage, day};
  if (activityManager.goToReader(file->path)) return true;
  arrival = {};
  return false;
}

// A page turn past either end of the file goes on in the next year's file.
bool EpubReaderActivity::turnDevotionalYear(const bool forward) {
  if (!section || devotionalState->days.empty()) return false;
  const bool atEnd = forward ? currentSpineIndex + 1 >= epub->getSpineItemsCount() && !section->isBuilding() &&
                                   section->currentPage + 1 >= section->pageCount
                             : currentSpineIndex == 0 && section->currentPage == 0;
  if (!atEnd) return false;
  const devotional::YearFile* file =
      devotional::nextYear(devotionalState->files, devotionalState->year, forward ? 1 : -1);
  if (!file || !openDevotionalYear(file->year, {1, 1}, !forward)) return false;
  if (forward) {
    // This reader draws no further page, so close the current one's time here.
    readerSession.noteTurn(true, true);
    bool fromChip = false;
    const int64_t epoch = readingSessionLog::clockNow(&fromChip);
    readerSession.onRenderComplete(millis(), epoch, fromChip, getProgressBasisPoints());
  }
  return true;
}

bool EpubReaderActivity::skipDevotionalDay(const int amount) {
  if (!section) return false;
  RenderLock lock;
  const int target = devotional::skipDay(devotionalState->days, devotionalState->year, currentSpineIndex,
                                         section->currentPage == 0, amount);
  if (target < 0) {
    const devotional::YearFile* file = devotional::nextYear(devotionalState->files, devotionalState->year, amount);
    return file && openDevotionalYear(file->year, amount < 0 ? devotional::Day{12, 31} : devotional::Day{1, 1}, false);
  }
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
    const auto& chosen = std::get<DevotionalDayResult>(result.data);
    const devotional::Day day{chosen.month, chosen.day};
    if (chosen.year != devotionalState->year) {
      openDevotionalYear(chosen.year, day, false);
      return;
    }
    RenderLock lock;
    clearDeferredReposition();
    pendingPageJump.reset();
    pendingOffsetJump.reset();
    bookFinished = false;
    currentSpineIndex = devotionalState->days.spineOf(day);
    nextPageNumber = 0;
    section.reset();
    notePlaceMove(false);
    requestUpdate();
  });
}

#endif  // CROSSPOINT_BIBLE
