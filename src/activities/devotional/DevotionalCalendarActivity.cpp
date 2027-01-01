#if CROSSPOINT_BIBLE

#include "DevotionalCalendarActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <components/controls/button.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <utility>

#include "MappedInputManager.h"
#include "activities/reader/ReaderUtils.h"
#include "components/AboveButtonText.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using Button = MappedInputManager::Button;

namespace {
constexpr int COLUMNS = 7;
constexpr int ROWS = 6;
constexpr int MAX_CELL_HEIGHT = 64;
constexpr int CELL_GAP = 6;
constexpr int SIDE_MARGIN = 16;
constexpr int TODAY_LINE = 3;

constexpr StrId MONTHS[] = {StrId::STR_JANUARY,   StrId::STR_FEBRUARY, StrId::STR_MARCH,    StrId::STR_APRIL,
                            StrId::STR_MAY,       StrId::STR_JUNE,     StrId::STR_JULY,     StrId::STR_AUGUST,
                            StrId::STR_SEPTEMBER, StrId::STR_OCTOBER,  StrId::STR_NOVEMBER, StrId::STR_DECEMBER};
constexpr StrId WEEKDAYS[COLUMNS] = {StrId::STR_SUN, StrId::STR_MON, StrId::STR_TUE, StrId::STR_WED,
                                     StrId::STR_THU, StrId::STR_FRI, StrId::STR_SAT};
}  // namespace

DevotionalCalendarActivity::DevotionalCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                       const DevotionalReaderState& state,
                                                       const devotional::Day current)
    : Activity("DevotionalCalendar", renderer, mappedInput),
      UiAppHost(renderer),
      state(state),
      year(state.year),
      chosen(current) {
  // Paging can reach February 29 in a year that has no such day.
  if (chosen.day > devotional::daysInMonth(year, chosen.month)) {
    chosen = devotional::step(state.days, year, {3, 1}, -1);
  }
}

void DevotionalCalendarActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.setScreen(&DevotionalCalendarActivity::screenTrampoline, this);
  requestUpdate();
}

void DevotionalCalendarActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<DevotionalCalendarActivity*>(user)->buildScreen(screen);
}

void DevotionalCalendarActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  const auto& theme = screen.theme();
  fui::TextStyle heading = theme.smallText;
  heading.align = fui::TextAlign::Center;
  const auto lineHeight = static_cast<int16_t>(screen.target().lineHeight(heading.font));
  const fui::Rect names = screen.takeTop(static_cast<int16_t>(lineHeight + CELL_GAP), CELL_GAP);
  const fui::Rect body = screen.body();
  const int width = (body.width - 2 * SIDE_MARGIN - (COLUMNS - 1) * CELL_GAP) / COLUMNS;
  const int height = std::min(MAX_CELL_HEIGHT, (body.height + CELL_GAP) / ROWS - CELL_GAP);
  if (width <= 0 || height <= 0) return;
  const auto columnX = [&body, width](const int column) {
    return static_cast<int16_t>(body.x + SIDE_MARGIN + column * (width + CELL_GAP));
  };
  for (int column = 0; column < COLUMNS; ++column) {
    const fui::Rect rect{columnX(column), names.y, static_cast<int16_t>(width), lineHeight};
    screen.target().text(rect, I18N.get(WEEKDAYS[column]), heading);
  }

  // Reused across cells; its styles are too large for the stack.
  static fui::ButtonProps cell;
  cell.inputMask = fui::InputNone;
  cell.text = theme.bodyText;
  cell.text.align = fui::TextAlign::Center;
  cell.styles = fui::defaultKeyStyles();
  cell.radius = 4;
  cell.minTouchSize = 0;
  char label[12];
  cell.label = label;
  const int firstColumn = devotional::weekday(year, {chosen.month, 1});
  const int count = devotional::daysInMonth(year, chosen.month);
  for (int number = 1; number <= count; ++number) {
    const devotional::Day day{chosen.month, number};
    const int at = firstColumn + number - 1;
    const fui::Rect rect{columnX(at % COLUMNS), static_cast<int16_t>(body.y + at / COLUMNS * (height + CELL_GAP)),
                         static_cast<int16_t>(width), static_cast<int16_t>(height)};
    snprintf(label, sizeof(label), "%d", number);
    if (days().spineOf(day) < 0) {  // no entry: a bare number that cannot be chosen
      const fui::Rect line{rect.x, static_cast<int16_t>(rect.y + (height - lineHeight) / 2), rect.width, lineHeight};
      screen.target().text(line, label, heading);
      continue;
    }
    const bool selected = day == chosen;
    cell.state = selected ? fui::StateSelected : fui::StateNormal;
    fui::button(screen.frame(), rect, cell);
    if (state.today == devotional::Date{year, day}) {
      const int inset = width / 4;
      const fui::Rect mark{static_cast<int16_t>(rect.x + inset), static_cast<int16_t>(rect.bottom() - 4 * TODAY_LINE),
                           static_cast<int16_t>(width - 2 * inset), TODAY_LINE};
      screen.target().fill(mark, fui::Paint::solid(selected ? fui::Color::White : fui::Color::Black));
    }
  }
  cell.label = nullptr;
}

void DevotionalCalendarActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char yearText[12];
  snprintf(yearText, sizeof(yearText), "%d", year);
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false),
                 I18N.get(MONTHS[chosen.month - 1]), yearText);
  renderUi();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), "-1", "+1");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (hasToday() && !mappedInput.hasTouch() && renderer.getOrientation() == GfxRenderer::Orientation::Portrait) {
    const auto roles = mappedInput.frontRolesInPhysicalOrder();
    const size_t index = std::find(roles.begin(), roles.end(), Button::Confirm) - roles.begin();
    if (index < roles.size()) drawAboveButton(renderer, index, TINY_FONT_ID, tr(STR_DEVOTIONAL_HOLD_TODAY));
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void DevotionalCalendarActivity::move(const int delta) {
  {
    RenderLock lock;
    const devotional::Day next = devotional::step(days(), year, chosen, delta);
    const devotional::YearFile* file = next == chosen ? devotional::nextYear(state.files, year, delta) : nullptr;
    chosen = next;
    if (file) {
      showYear(file->year);
      chosen = days().dayAt(delta < 0 ? INT_MAX : -1);
    }
  }
  requestUpdate();
}

void DevotionalCalendarActivity::showYear(const int newYear) {
  year = newYear;
  if (year != state.year) otherDays = devotional::DayMap::everyDay(year);
}

bool DevotionalCalendarActivity::hasToday() const { return devotional::findYear(state.files, state.today.year); }

void DevotionalCalendarActivity::open(const devotional::Date& date) {
  setResult(DevotionalDayResult{date.year, date.day.month, date.day.day});
  finish();
}

void DevotionalCalendarActivity::loop() {
  if (hasToday() && mappedInput.wasLongPressed(Button::Confirm, ReaderUtils::BOOKMARK_HOLD_MS)) {
    open(state.today);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    if (days().spineOf(chosen) >= 0) open({year, chosen});
    return;
  }
  // A remote's clicks keep their direction in every orientation.
  const int forward = mappedInput.isNavDirectionSwapped() && !mappedInput.hasRemoteClick() ? -1 : 1;
  const int down = mappedInput.isNavDirectionSwapped() ? -1 : 1;
  buttonNavigator.onPressAndContinuous({Button::Left}, [this, forward] { move(-forward); });
  buttonNavigator.onPressAndContinuous({Button::Right}, [this, forward] { move(forward); });
  buttonNavigator.onPressAndContinuous({Button::Up}, [this, down] { move(-down * COLUMNS); });
  buttonNavigator.onPressAndContinuous({Button::Down}, [this, down] { move(down * COLUMNS); });
}

#endif  // CROSSPOINT_BIBLE
