#pragma once

#include <PlanGuide.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

// The plan and lectionary in /Bibles, and /.crosspoint/plan-<id>.json and reading-plan.json.
// See docs/reading-plan-format.md.
namespace planStore {

// Whether this firmware can read `file` as the plan or lectionary that belongs at `path`.
// True for any other path.
bool isReadable(const std::string& path, const char* file);
// True when the card has a plan, valid or not.
bool installed();
// True when today's reading is done and nothing is overdue, for the Home icon. Does not start the plan.
bool isUpToDate();
// The plan with its progress, and today's date. nullptr when it is missing or invalid, which is logged.
std::unique_ptr<readingplan::Guide> load();
// Call before marking a reading, since a reader may stay open into the next day.
void refreshToday(readingplan::Guide& guide);
// False when the progress could not be saved.
bool save(const readingplan::Guide& guide);

// Where the reader was in a reading. The Bible's own place is separate.
struct Place {
  std::string plan;
  std::string bible;  // path
  readingplan::Key key;
  int passage = 0;
  int spine = 0;
  int page = 0;
  int pageCount = 0;
  std::optional<uint32_t> offset;
  // The Bible was last open for this reading, so waking up returns to it.
  bool open = false;
};
// Empty `plan` when there is none.
Place loadPlace();
bool savePlace(const Place& place);

}  // namespace planStore
