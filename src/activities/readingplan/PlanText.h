#pragma once

#include <BibleIndex.h>
#include <FreeInkUI.h>
#include <PlanGuide.h>

#include <cstddef>
#include <string>

// What the plan screen and the closing screen have in common.
namespace planText {
// "Jan 10"
void shortDate(readingplan::DayNumber day, char* text, size_t size);
std::string passage(const readingplan::Guide& guide, readingplan::Key key, int index, const bible::Index& bible);
// "Genesis 8–9, Luke 3"
std::string passages(const readingplan::Guide& guide, readingplan::Key key, const bible::Index& bible);
// How many readings are overdue, or that none are.
void pace(const readingplan::Guide& guide, char* text, size_t size);
void drawCheck(freeink::ui::DrawTarget& target, const freeink::ui::Rect& box, freeink::ui::Color color);
}  // namespace planText
