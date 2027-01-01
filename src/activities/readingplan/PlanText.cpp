#if CROSSPOINT_BIBLE

#include "PlanText.h"

#include <I18n.h>

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace fui = freeink::ui;

void planText::shortDate(const readingplan::DayNumber day, char* text, const size_t size) {
  constexpr StrId MONTHS[] = {StrId::STR_JAN_SHORT, StrId::STR_FEB_SHORT, StrId::STR_MAR_SHORT, StrId::STR_APR_SHORT,
                              StrId::STR_MAY_SHORT, StrId::STR_JUN_SHORT, StrId::STR_JUL_SHORT, StrId::STR_AUG_SHORT,
                              StrId::STR_SEP_SHORT, StrId::STR_OCT_SHORT, StrId::STR_NOV_SHORT, StrId::STR_DEC_SHORT};
  const std::chrono::year_month_day date{std::chrono::sys_days(std::chrono::days(day))};
  snprintf(text, size, "%s %u", I18N.get(MONTHS[static_cast<unsigned>(date.month()) - 1]),
           static_cast<unsigned>(date.day()));
}

std::string planText::passage(const readingplan::Guide& guide, const readingplan::Key key, const int index,
                              const bible::Index& bible) {
  const readingplan::Passage& passage = guide.passage(key, index);
  std::string label = readingplan::passageLabel(passage, bible);
  // A Bible without the book cannot name it.
  return label.empty() ? std::string(passage.book) : label;
}

std::string planText::passages(const readingplan::Guide& guide, const readingplan::Key key, const bible::Index& bible) {
  std::string text;
  for (int i = 0; i < guide.passageCount(key); ++i) {
    if (i > 0) text += ", ";
    text += passage(guide, key, i, bible);
  }
  return text;
}

void planText::pace(const readingplan::Guide& guide, char* text, const size_t size) {
  const int overdue = guide.overdue();
  if (guide.allDone()) {
    snprintf(text, size, "%s", tr(STR_PLAN_ALL_DONE));
  } else if (guide.currentWeek() == 0) {
    // Nothing is due yet, or the clock is not set.
    snprintf(text, size, "%s", guide.today == readingplan::NO_DAY ? tr(STR_DEVOTIONAL_NO_CLOCK) : "");
  } else if (overdue == 0) {
    snprintf(text, size, "%s", tr(STR_PLAN_CAUGHT_UP));
  } else if (overdue == 1) {
    snprintf(text, size, "%s", tr(STR_PLAN_ONE_OVERDUE));
  } else {
    snprintf(text, size, tr(STR_PLAN_OVERDUE), overdue);
  }
}

void planText::drawCheck(fui::DrawTarget& target, const fui::Rect& box, const fui::Color color) {
  const int size = std::min<int>(box.width, box.height);
  const int thick = std::max(2, size / 13);
  const auto point = [&box, size](const int x, const int y) {
    return fui::Point{static_cast<int16_t>(box.x + size * x / 20), static_cast<int16_t>(box.y + size * y / 20)};
  };
  const auto paint = fui::Paint::solid(color);
  target.line(point(5, 10), point(9, 14), static_cast<uint8_t>(thick), paint);
  target.line(point(9, 14), point(15, 6), static_cast<uint8_t>(thick), paint);
}

#endif  // CROSSPOINT_BIBLE
