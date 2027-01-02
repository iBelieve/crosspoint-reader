#if CROSSPOINT_BIBLE

#include "ReadingPlanActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <components/controls/button.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "MappedInputManager.h"
#include "PlanReaderHooks.h"
#include "PlanText.h"
#include "ReadingPlanStore.h"
#include "activities/ActivityManager.h"
#include "activities/bible/BibleLibrary.h"
#include "activities/reader/ReaderUtils.h"
#include "components/AboveButtonText.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using Button = MappedInputManager::Button;
using readingplan::Key;

namespace {
constexpr int SIDE_MARGIN = 20;
constexpr int LABEL_WIDTH = 82;
constexpr int SUNDAY_GAP = 12;
constexpr int CELL_GAP = 6;
constexpr int MAX_CELL = 52;
constexpr int WEEKS_SHOWN = 5;
constexpr int CHECK_BOX = 24;
constexpr int PASSAGE_GAP = 12;
// Lines of text kept free below the weeks: the heading, the part, four passages, and the note.
constexpr int READING_LINES = 7;

fui::Rect rect(const int x, const int y, const int width, const int height) {
  return {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(width), static_cast<int16_t>(height)};
}

// The left edge of a day's box within the screen's body.
int cellX(const int day, const int rowHeight) {
  return SIDE_MARGIN + LABEL_WIDTH + (day - 1) * rowHeight + (day == readingplan::SUNDAY ? SUNDAY_GAP : 0);
}
}  // namespace

ReadingPlanActivity::ReadingPlanActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity(NAME, renderer, mappedInput), UiAppHost(renderer), fromHome(true) {}

ReadingPlanActivity::ReadingPlanActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         readingplan::Guide& guide, const bible::Index& index, const Key current)
    : Activity(NAME, renderer, mappedInput),
      UiAppHost(renderer),
      guide(&guide),
      index(&index),
      fromHome(false),
      chosen(current) {}

void ReadingPlanActivity::onEnter() {
  Activity::onEnter();
  if (fromHome) load();
  resetUi();
  app.setScreen(&ReadingPlanActivity::screenTrampoline, this);
  requestUpdate();
}

void ReadingPlanActivity::load() {
  biblePath = bibleLibrary::homePath();
  ownIndex = makeUniqueNoThrow<bible::Index>();
  if (biblePath.empty() || !ownIndex || !bibleLibrary::readIndex(biblePath, *ownIndex)) {
    biblePath.clear();
    return;
  }
  ownGuide = planStore::load();
  if (!ownGuide) return;
  guide = ownGuide.get();
  index = ownIndex.get();
  chosen = guide->opening();
}

void ReadingPlanActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<ReadingPlanActivity*>(user)->buildScreen(screen);
}

void ReadingPlanActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  if (!guide) {
    buildProblem(screen);
    return;
  }
  const auto& theme = screen.theme();
  fui::TextStyle heading = theme.smallText;
  heading.align = fui::TextAlign::Center;
  const int smallLine = screen.target().lineHeight(heading.font);
  const int line = screen.target().lineHeight(theme.bodyText.font) + PASSAGE_GAP;
  const fui::Rect names = screen.takeTop(static_cast<int16_t>(smallLine + CELL_GAP), 0);
  const fui::Rect body = screen.body();
  const int cells = body.width - 2 * SIDE_MARGIN - LABEL_WIDTH - SUNDAY_GAP;
  const int cell = std::min(MAX_CELL, cells / readingplan::SUNDAY - CELL_GAP);
  const int rowHeight = cell + CELL_GAP;
  const int rows = std::clamp((body.height - READING_LINES * line) / rowHeight, 1, WEEKS_SHOWN);
  if (cell <= 0) return;
  if (!guide->lessons.empty()) {
    screen.target().text(rect(body.x + cellX(readingplan::SUNDAY, rowHeight), names.y, cell, smallLine), tr(STR_SUN),
                         heading);
  }
  buildWeeks(screen, body, rows, rowHeight);
  const int below = body.y + rows * rowHeight + CELL_GAP;
  screen.target().fill(rect(body.x + SIDE_MARGIN, below, body.width - 2 * SIDE_MARGIN, 1),
                       fui::Paint::solid(fui::Color::Black));
  buildReading(screen, rect(body.x + SIDE_MARGIN, below + PASSAGE_GAP, body.width - 2 * SIDE_MARGIN,
                            body.bottom() - below - PASSAGE_GAP));
}

void ReadingPlanActivity::buildProblem(UiScreen& screen) const {
  const fui::Rect body = screen.body();
  const int middle = body.y + body.height / 2 - 60;
  const Rect area{body.x + 40, middle, body.width - 80, 160};
  const bool noBible = biblePath.empty();
  UITheme::drawCenteredWrappedText(renderer, Rect{area.x, area.y - 60, area.width, 50}, UI_12_FONT_ID,
                                   noBible ? tr(STR_BIBLE_MISSING) : tr(STR_PLAN_UNREADABLE), 2, true,
                                   EpdFontFamily::BOLD);
  UITheme::drawCenteredWrappedText(renderer, area, UI_10_FONT_ID,
                                   noBible ? tr(STR_BIBLE_MISSING_HINT) : tr(STR_PLAN_UNREADABLE_HINT), 6, true,
                                   EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);
}

void ReadingPlanActivity::weekLabel(const int week, char* text, const size_t size) const {
  const readingplan::DayNumber date = guide->dateOf(week);
  if (date == readingplan::NO_DAY) {
    snprintf(text, size, tr(STR_PLAN_WEEK), week);
  } else {
    planText::shortDate(date, text, size);
  }
}

void ReadingPlanActivity::buildWeeks(UiScreen& screen, const fui::Rect& area, const int rows, const int rowHeight) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  const int cell = rowHeight - CELL_GAP;
  const int line = target.lineHeight(theme.smallText.font);
  // Reused across cells; its styles are too large for the stack.
  static fui::ButtonProps props;
  props.inputMask = fui::InputNone;
  props.text = theme.bodyText;
  props.text.align = fui::TextAlign::Center;
  props.styles = fui::defaultKeyStyles();
  props.radius = 4;
  props.minTouchSize = 0;
  const int first = readingplan::firstVisibleWeek(chosen.week, rows, guide->lastWeek());
  for (int row = 0; row < rows && first + row <= guide->lastWeek(); ++row) {
    const int week = first + row;
    const int y = area.y + row * rowHeight;
    char label[24];
    weekLabel(week, label, sizeof(label));
    const int labelY = y + (cell - line) / 2;
    target.text(rect(area.x + SIDE_MARGIN, labelY, LABEL_WIDTH, line), label, theme.smallText);
    if (week == guide->currentWeek()) {
      const int width = target.measureText(theme.smallText.font, label, theme.smallText).width;
      target.fill(rect(area.x + SIDE_MARGIN, labelY + line + 1, width, 3), fui::Paint::solid(fui::Color::Black));
    }
    for (int day = 1; day <= readingplan::SUNDAY; ++day) {
      const Key key{static_cast<uint8_t>(week), static_cast<uint8_t>(day)};
      if (!guide->has(key)) continue;
      const fui::Rect box = rect(area.x + cellX(day, rowHeight), y, cell, cell);
      const bool selected = key == chosen;
      const bool done = guide->isDone(key);
      char number[4];
      snprintf(number, sizeof(number), "%d", day);
      const char* text = day == readingplan::SUNDAY ? tr(STR_PLAN_SUNDAY_LETTER) : number;
      props.label = done ? "" : text;
      props.state = selected ? fui::StateSelected : fui::StateNormal;
      fui::button(screen.frame(), box, props);
      if (done) planText::drawCheck(target, box, selected ? fui::Color::White : fui::Color::Black);
    }
  }
  props.label = nullptr;
}

void ReadingPlanActivity::buildReading(UiScreen& screen, const fui::Rect& area) {
  const auto& theme = screen.theme();
  auto& target = screen.target();
  const int bodyLine = target.lineHeight(theme.bodyText.font);
  const int smallLine = target.lineHeight(theme.smallText.font);
  fui::TextStyle bold = theme.bodyText;
  bold.bold = true;
  fui::TextStyle right = theme.smallText;
  right.align = fui::TextAlign::Right;
  int y = area.y;
  char text[96];
  const int plannedAt = guide->plan.find(chosen);
  if (plannedAt < 0) {
    const readingplan::Lesson* sunday = guide->lesson(chosen);
    target.text(rect(area.x, y, area.width, bodyLine), sunday ? sunday->name.c_str() : "", bold);
    y += bodyLine + PASSAGE_GAP;
  } else {
    const readingplan::Reading& reading = guide->plan.reading(plannedAt);
    snprintf(text, sizeof(text), tr(STR_PLAN_READING), chosen.week, chosen.day);
    target.text(rect(area.x, y, area.width, bodyLine), text, bold);
    snprintf(text, sizeof(text), tr(STR_PLAN_MINUTES), reading.minutes);
    target.text(rect(area.x, y + bodyLine - smallLine, area.width, smallLine), text, right);
    y += bodyLine;
    const std::string& part = guide->plan.partName(reading);
    if (!part.empty()) {
      target.text(rect(area.x, y, area.width, smallLine), part.c_str(), theme.smallText);
      y += smallLine;
    }
    y += PASSAGE_GAP;
  }
  const int noteY = area.bottom() - smallLine;
  const int bottom = noteY - CELL_GAP - smallLine;
  const int count = guide->passageCount(chosen);
  for (int i = 0; i < count && y + bodyLine <= bottom; ++i) {
    if (i + 1 < count && y + 2 * bodyLine + PASSAGE_GAP > bottom) {
      target.text(rect(area.x, y, area.width, bodyLine), "\xE2\x80\xA6", theme.bodyText);
      break;
    }
    const fui::Rect box = rect(area.x, y + (bodyLine - CHECK_BOX) / 2, CHECK_BOX, CHECK_BOX);
    target.stroke(box, fui::Paint::solid(fui::Color::Black), 2, 4);
    if (guide->isPassageRead(chosen, i)) planText::drawCheck(target, box, fui::Color::Black);
    const int x = area.x + CHECK_BOX + PASSAGE_GAP;
    const std::string label = planText::passage(*guide, chosen, i, *index);
    target.text(rect(x, y, area.right() - x, bodyLine), label.c_str(), theme.bodyText);
    y += bodyLine + PASSAGE_GAP;
  }
  if (saveFailed) {
    snprintf(text, sizeof(text), "%s", tr(STR_PLAN_SAVE_FAILED));
  } else if (!guide->isIn(chosen, *index)) {
    snprintf(text, sizeof(text), tr(STR_PLAN_NOT_IN_BIBLE), index->id());
  } else {
    planText::pace(*guide, text, sizeof(text));
  }
  target.text(rect(area.x, bottom, area.width, smallLine), text, theme.smallText);
}

void ReadingPlanActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char done[48] = "";
  if (guide) {
    snprintf(done, sizeof(done), tr(STR_PLAN_DONE_COUNT), guide->progress.countDone(guide->plan), guide->plan.count());
  }
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_DAILY_READING),
                 guide ? done : nullptr);
  renderUi();
  const auto labels = guide ? mappedInput.mapLabels(tr(STR_BACK), tr(STR_PLAN_READ), tr(STR_DEVOTIONAL_DAY_BACK),
                                                    tr(STR_DEVOTIONAL_DAY_FORWARD))
                            : mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (guide) drawHoldHints();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void ReadingPlanActivity::drawHoldHints() {
  if (mappedInput.hasTouch() || renderer.getOrientation() != GfxRenderer::Orientation::Portrait) return;
  const auto roles = mappedInput.frontRolesInPhysicalOrder();
  const auto indexOf = [&roles](const Button button) {
    return static_cast<size_t>(std::find(roles.begin(), roles.end(), button) - roles.begin());
  };
  const size_t confirm = indexOf(Button::Confirm);
  if (confirm < roles.size()) {
    drawAboveButtons(renderer, buttonHintCenter(confirm), SMALL_FONT_ID,
                     guide->isDone(chosen) ? tr(STR_PLAN_HOLD_NOT_DONE) : tr(STR_PLAN_HOLD_DONE));
  }
  // One hint between the two day buttons, which fits only when they are side by side.
  const size_t left = std::min(indexOf(Button::Left), indexOf(Button::Right));
  const size_t right = std::max(indexOf(Button::Left), indexOf(Button::Right));
  if (right < roles.size() && right == left + 1) {
    drawAboveButtons(renderer, (buttonHintCenter(left) + buttonHintCenter(right)) / 2, SMALL_FONT_ID,
                     tr(STR_PLAN_HOLD_WEEK));
  }
}

void ReadingPlanActivity::select(const Key key) {
  {
    RenderLock lock;
    chosen = key;
  }
  requestUpdate();
}

void ReadingPlanActivity::toggleDone() {
  {
    RenderLock lock;
    planStore::refreshToday(*guide);
    guide->setDone(chosen, !guide->isDone(chosen));
    saveFailed = !planStore::save(*guide);
  }
  requestUpdate();
}

void ReadingPlanActivity::read() {
  if (!guide->isIn(chosen, *index)) return;  // the screen says so
  if (fromHome) {
    planReader::request(biblePath, chosen);
    activityManager.goToReader(biblePath);
    return;
  }
  setResult(PlanReadingResult{chosen.week, chosen.day});
  finish();
}

void ReadingPlanActivity::loop() {
  if (guide && mappedInput.wasLongPressed(Button::Confirm, ReaderUtils::BOOKMARK_HOLD_MS)) {
    toggleDone();
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    if (fromHome) {
      onGoHome();
      return;
    }
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }
  if (!guide) return;
  if (mappedInput.wasReleased(Button::Confirm)) {
    read();
    return;
  }
  // A remote's clicks keep their direction in every orientation.
  const int forward = mappedInput.isNavDirectionSwapped() && !mappedInput.hasRemoteClick() ? -1 : 1;
  const int down = mappedInput.isNavDirectionSwapped() ? -1 : 1;
  // A front button moves by a reading and a side button by a week. Holding either one moves further.
  buttonNavigator.onRelease({Button::Left}, [this, forward] { select(guide->step(chosen, -forward)); });
  buttonNavigator.onRelease({Button::Right}, [this, forward] { select(guide->step(chosen, forward)); });
  buttonNavigator.onContinuous({Button::Left}, [this, forward] { select(guide->stepWeek(chosen, -forward)); });
  buttonNavigator.onContinuous({Button::Right}, [this, forward] { select(guide->stepWeek(chosen, forward)); });
  buttonNavigator.onRelease({Button::Up}, [this, down] { select(guide->stepWeek(chosen, -down)); });
  buttonNavigator.onRelease({Button::Down}, [this, down] { select(guide->stepWeek(chosen, down)); });
  buttonNavigator.onContinuous({Button::Up},
                               [this, down] { select(guide->stepWeek(chosen, -down * (WEEKS_SHOWN - 1))); });
  buttonNavigator.onContinuous({Button::Down},
                               [this, down] { select(guide->stepWeek(chosen, down * (WEEKS_SHOWN - 1))); });
}

#endif  // CROSSPOINT_BIBLE
