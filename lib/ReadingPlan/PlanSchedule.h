#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "PlanProgress.h"
#include "ReadingPlan.h"

// Dates for a reading plan, and the Sunday and festival readings. See docs/reading-plan-format.md.
namespace readingplan {

// Days since January 1, 1970. Every day this code accepts is from 2000 to 2099.
using DayNumber = int32_t;
inline constexpr DayNumber NO_DAY = -1;

// Reads "2027-01-10". NO_DAY for anything else.
DayNumber parseDate(std::string_view text);
std::string dateText(DayNumber day);
// The first and last day of the plan week that `day` is in. Saturday and Sunday are for catching up.
DayNumber mondayOf(DayNumber day);
DayNumber sundayOf(DayNumber day);

// The Monday that week 1 of a plan begins on, for a plan opened first on `today`.
// Late in a week it is the next one, so that nobody starts out behind.
DayNumber startOfPlan(DayNumber today);
// The plan's week on `today`; below 1 before the plan starts.
int weekOn(DayNumber start, DayNumber today);
DayNumber mondayOfWeek(DayNumber start, int week);
// Unread readings from the weeks before `week`.
int countOverdue(const Plan& plan, const Progress& progress, int week);
// The Sunday whose readings the plan opens to: today, or tomorrow on a Saturday. NO_DAY before week 1, or unless they
// are unread and every reading up to that Sunday is done.
DayNumber sundayToOpen(const Plan& plan, const Progress& progress, DayNumber start, DayNumber today);

inline constexpr size_t MAX_LECTIONARY_PASSAGES = 8;

// The readings of one Sunday or festival.
struct Lesson {
  DayNumber day = NO_DAY;
  std::string name;
  uint8_t passageCount = 0;
  std::array<Passage, MAX_LECTIONARY_PASSAGES> passages;
};
bool isLectionaryHeader(std::string_view line);
// Leaves `lesson` alone when the line is not one.
bool parseLesson(std::string_view line, Lesson& lesson);

}  // namespace readingplan
