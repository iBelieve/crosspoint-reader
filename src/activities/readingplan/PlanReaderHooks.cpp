#if CROSSPOINT_BIBLE

#include "PlanReaderHooks.h"

#include <BlePageTurner.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "PlanReaderState.h"
#include "ReadingDoneActivity.h"
#include "ReadingPlanActivity.h"
#include "ReadingPlanStore.h"
#include "activities/ActivityManager.h"
#include "activities/bible/BibleStore.h"
#include "activities/reader/EpubReaderActivity.h"

using readingplan::Key;
using readingplan::Range;

namespace {
struct Request {
  std::string bible;  // empty: none
  Key key;
  int passage = 0;  // after a version switch
  bool waking = false;
  bool arrived = false;  // a version switch has already placed the reader
};
Request pending;
bool planOpen = false;
}  // namespace

void planReader::request(const std::string& biblePath, const Key key) {
  pending = {};
  pending.bible = biblePath;
  pending.key = key;
}

void planReader::resume(const std::string& path) {
  const planStore::Place place = planStore::loadPlace();
  if (!place.open || place.bible != path) return;
  request(path, place.key);
  pending.waking = true;
}

void planReader::cancel() { pending = {}; }

bool planReader::reading() { return planOpen; }

void EpubReaderActivity::loadPlan() {
  const Request request = std::exchange(pending, {});
  planOpen = false;
  if (!bibleState) return;
  planStore::Place place = planStore::loadPlace();
  if (request.bible != bookPath) {
    if (place.open) {  // the Bible is open for itself now, and waking must not return to the reading
      place.open = false;
      planStore::savePlace(place);
    }
    return;
  }
  auto state = makeUniqueNoThrow<PlanReaderState>();
  if (!state) {
    LOG_ERR("PLAN", "OOM: reading");
    return;
  }
  state->guide = planStore::load();
  if (!state->guide || !state->guide->has(request.key)) return;
  if (request.waking && place.plan != state->guide->plan.id()) {  // another plan's week and day mean nothing here
    place.open = false;
    planStore::savePlace(place);
    return;
  }
  planState = std::move(state);
  if (!setPlanReading(request.key)) {
    planState.reset();
    return;
  }
  planOpen = true;
  bibleState->inPlan = true;
  bibleState->moved = false;  // arriving from another version is no move of the Bible itself
  bibleStore::rememberVersion(bibleState->index.id());
  fallbackSpineIndex = -1;  // the Bible's own saved place is not touched

  const readingplan::Guide& guide = *planState->guide;
  const bool saved = place.plan == guide.plan.id() && place.bible == bookPath && place.key == request.key &&
                     place.passage >= 0 && place.passage < static_cast<int>(planState->ranges.size());
  if (request.arrived) {
    planState->passage = request.passage;
  } else if (saved && (request.waking || !guide.isDone(request.key)) &&
             place.spine >= planState->ranges[place.passage].firstSpine &&
             place.spine <= planState->ranges[place.passage].lastSpine) {
    planState->passage = place.passage;
    pendingOffsetJump.reset();
    currentSpineIndex = place.spine;
    cachedSpineIndex = place.spine;
    nextPageNumber = place.page;
    cachedChapterTotalPageCount = place.pageCount;
    cachedVisibleTextOffset = place.offset;
  } else {
    startPlanPassage(guide.nextPassage(request.key), false);
  }
  LOG_INF("PLAN", "Opened week %d, day %d, passage %d at spine %d", request.key.week, request.key.day,
          planState->passage + 1, currentSpineIndex);
}

void EpubReaderActivity::closePlan() {
  if (planState) planOpen = false;
}

// False when this Bible lacks one of the passages.
bool EpubReaderActivity::setPlanReading(const Key key) {
  PlanReaderState& state = *planState;
  const readingplan::Guide& guide = *state.guide;
  std::vector<Range> ranges;
  for (int i = 0; i < guide.passageCount(key); ++i) {
    Range range;
    if (!readingplan::resolvePassage(guide.passage(key, i), bibleState->index, range)) {
      LOG_ERR("PLAN", "%s lacks %s %d", bibleState->index.id(), guide.passage(key, i).book,
              guide.passage(key, i).lastChapter);
      return false;
    }
    ranges.push_back(range);
  }
  if (ranges.empty()) return false;
  bibleState->versionsScanned = false;  // the menu offers only versions with every passage
  state.key = key;
  state.ranges = std::move(ranges);
  state.passage = 0;
  state.finished = false;
  return true;
}

// The excerpt of the open chapter, before its layout is loaded.
void EpubReaderActivity::findPlanExcerpt() {
  PlanReaderState& state = *planState;
  if (state.excerptSpine == currentSpineIndex) return;
  state.excerptSpine = currentSpineIndex;
  state.excerpt = {};
  const Range& range = state.range();
  if (currentSpineIndex < range.firstSpine || currentSpineIndex > range.lastSpine) return;
  const int firstVerse = currentSpineIndex == range.firstSpine ? range.firstVerse : 0;
  const int lastVerse = currentSpineIndex == range.lastSpine ? range.lastVerse : 0;
  Section(epub, currentSpineIndex, renderer).findExcerpt(firstVerse, lastVerse, state.excerpt);
  if (state.key.day == readingplan::SUNDAY) return;  // a Sunday's readings are not in the order of events
  const readingplan::Passage& passage = state.guide->passage(state.key, state.passage);
  state.excerpt.note =
      state.guide->plan.date(passage.book, passage.firstChapter + currentSpineIndex - range.firstSpine);
}

// The caller holds a RenderLock, or the reader is still loading.
void EpubReaderActivity::startPlanPassage(const int passage, const bool atEnd) {
  PlanReaderState& state = *planState;
  state.passage = passage;
  state.excerptSpine = -1;
  const Range& range = state.range();
  clearDeferredReposition();
  pendingPageJump.reset();
  pendingOffsetJump.reset();
  currentSpineIndex = atEnd ? range.lastSpine : range.firstSpine;
  cachedSpineIndex = currentSpineIndex;
  nextPageNumber = 0;
  bookFinished = false;
  section.reset();
  lastSavedSpineIndex = -1;  // the same page of the same chapter is a new place in another passage
  if (atEnd) pendingPageJump = std::numeric_limits<uint16_t>::max();
  noteBibleMove(false);
}

bool EpubReaderActivity::atPlanPassageEnd() const {
  const int last = planState->range().lastSpine;
  if (!section || currentSpineIndex < last) return false;
  if (currentSpineIndex > last) return true;
  return !section->isBuilding() && !section->isPartial() && section->currentPage + 1 >= section->pageCount;
}

bool EpubReaderActivity::atPlanPassageStart() const {
  const int first = planState->range().firstSpine;
  if (!section || currentSpineIndex > first) return false;
  return currentSpineIndex < first || section->currentPage <= 0;
}

// A page turn past either end of a passage goes on in the next or previous one. The caller holds a RenderLock.
bool EpubReaderActivity::turnPlanPassage(const bool forward) {
  PlanReaderState& state = *planState;
  if (state.finished) return true;
  if (!forward) {
    if (!atPlanPassageStart()) return false;
    if (state.passage > 0) startPlanPassage(state.passage - 1, true);
    return true;
  }
  if (!atPlanPassageEnd()) return false;
  planStore::refreshToday(*state.guide);
  if (state.guide->finishPassage(state.key, state.passage) && !planStore::save(*state.guide)) {
    LOG_ERR("PLAN", "Could not save the progress");
    state.saveFailed = true;
  }
  bleturner::acknowledgeLinkNote();
  lastPageTurnTime = millis();
  if (state.passage + 1 < static_cast<int>(state.ranges.size())) {
    startPlanPassage(state.passage + 1, false);
  } else {
    state.finished = true;
  }
  return true;
}

// Holding a page button goes to the next passage, or to the start of this one or the one before.
bool EpubReaderActivity::skipPlanPassage(const int amount) {
  RenderLock lock;
  if (!section) return false;
  int target = planState->passage;
  if (amount > 0) {
    ++target;
  } else if (atPlanPassageStart()) {
    --target;
  }
  if (target < 0 || target >= static_cast<int>(planState->ranges.size())) return false;
  bleturner::acknowledgeLinkNote();
  startPlanPassage(target, false);
  return true;
}

bool EpubReaderActivity::savePlanPlace(const int spine, const int page, const int pageCount,
                                       const std::optional<uint32_t> offset) const {
  planStore::Place place;
  place.plan = planState->guide->plan.id();
  place.bible = bookPath;
  place.key = planState->key;
  place.passage = planState->passage;
  place.spine = spine;
  place.page = page;
  place.pageCount = pageCount;
  place.offset = offset;
  place.open = true;
  return planStore::savePlace(place);
}

void EpubReaderActivity::openPlanReading(const Key key) {
  RenderLock lock;
  // Choosing the open reading returns to its page, unless it is finished.
  if (key == planState->key && !planState->guide->isDone(key)) {
    planState->finished = false;
    return;
  }
  if (!setPlanReading(key)) return;
  startPlanPassage(planState->guide->nextPassage(key), false);
}

void EpubReaderActivity::openPlan(const Key selected) {
  bibleState->deferredAction = -1;
  planStore::refreshToday(*planState->guide);
  auto plan =
      makeUniqueNoThrow<ReadingPlanActivity>(renderer, mappedInput, *planState->guide, bibleState->index, selected);
  if (!plan) {
    LOG_ERR("PLAN", "OOM: plan screen");
    return;
  }
  pauseForBibleScreen();
  {
    RenderLock lock;
    releaseLayoutForBible();
  }
  startActivityForResult(std::move(plan), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      const auto& chosen = std::get<PlanReadingResult>(result.data);
      openPlanReading({chosen.week, chosen.day});
    }
    requestUpdate();
  });
}

void EpubReaderActivity::showPlanDone() {
  {
    RenderLock lock;
    planState->finished = false;
    readerSession.noteTurn(true, true);
  }
  auto done = makeUniqueNoThrow<ReadingDoneActivity>(renderer, mappedInput, *planState->guide, bibleState->index,
                                                     planState->key, std::exchange(planState->saveFailed, false));
  if (!done) {
    LOG_ERR("PLAN", "OOM: closing screen");
    return;
  }
  pauseForBibleScreen();
  {
    RenderLock lock;
    releaseLayoutForBible();
  }
  startActivityForResult(std::move(done), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    const auto& chosen = std::get<PlanReadingResult>(result.data);
    if (chosen.week == 0) {
      openPlan(planState->key);
      return;
    }
    const Key next{chosen.week, chosen.day};
    if (!planState->guide->isIn(next, bibleState->index)) {  // the plan screen says so
      openPlan(next);
      return;
    }
    if (next == planState->key) {  // passages were skipped, so the same reading goes on
      RenderLock lock;
      startPlanPassage(planState->guide->nextPassage(next), false);
    } else {
      openPlanReading(next);
    }
    requestUpdate();
  });
}

void EpubReaderActivity::carryPlanTo(const std::string& biblePath) const {
  planReader::request(biblePath, planState->key);
  pending.passage = planState->passage;
  pending.arrived = true;
}

#endif  // CROSSPOINT_BIBLE
