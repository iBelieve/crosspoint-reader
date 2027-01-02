#include "PlanProgress.h"

#include <algorithm>

#include "PlanSchedule.h"

namespace readingplan {

namespace {
constexpr int VERSION = 1;

uint8_t allPassages(const Reading& reading) { return static_cast<uint8_t>((1u << reading.passageCount) - 1); }

bool readKey(JsonVariantConst item, Key& key) {
  const int week = item[0] | 0;
  const int day = item[1] | 0;
  if (week < 1 || week > MAX_WEEKS || day < 1 || day > DAYS_PER_WEEK) return false;
  key = {static_cast<uint8_t>(week), static_cast<uint8_t>(day)};
  return true;
}
}  // namespace

const Progress::Entry* Progress::find(const Key key) const {
  const auto at = std::lower_bound(entries.begin(), entries.end(), key,
                                   [](const Entry& entry, const Key wanted) { return entry.key < wanted; });
  return at != entries.end() && at->key == key ? &*at : nullptr;
}

Progress::Entry& Progress::at(const Key key) {
  const auto place = std::lower_bound(entries.begin(), entries.end(), key,
                                      [](const Entry& entry, const Key wanted) { return entry.key < wanted; });
  if (place != entries.end() && place->key == key) return *place;
  Entry entry;
  entry.key = key;
  return *entries.insert(place, entry);
}

bool Progress::isDone(const Key key) const {
  const Entry* entry = find(key);
  return entry && entry->done;
}

bool Progress::isPassageRead(const Reading& reading, const int passage) const {
  const Entry* entry = find(reading.key);
  return entry && (entry->done || (entry->passages >> passage & 1) != 0);
}

bool Progress::finishPassage(const Reading& reading, const int passage, const int32_t today) {
  if (passage < 0 || passage >= reading.passageCount || isDone(reading.key)) return false;
  Entry& entry = at(reading.key);
  const uint8_t before = entry.passages;
  entry.passages = static_cast<uint8_t>(before | 1u << passage);
  const uint8_t all = allPassages(reading);
  // Also true when the plan has since dropped the passages that were unread.
  if ((entry.passages & all) == all) {
    setDone(reading.key, true, today);
    return true;
  }
  return entry.passages != before;
}

void Progress::setDone(const Key key, const bool done, const int32_t today) {
  Entry& entry = at(key);
  entry.done = done;
  entry.passages = 0;
  entry.day = done ? today : NO_DAY;
}

bool Progress::isDoneOn(const int32_t day) const {
  return day != NO_DAY &&
         std::any_of(entries.begin(), entries.end(), [day](const Entry& entry) { return entry.day == day; });
}

int Progress::nextPassage(const Reading& reading) const {
  for (int i = 0; i < reading.passageCount; ++i) {
    if (!isPassageRead(reading, i)) return i;
  }
  return 0;
}

int Progress::firstUnread(const Plan& plan) const {
  for (int i = 0; i < plan.count(); ++i) {
    if (!isDone(plan.reading(i).key)) return i;
  }
  return -1;
}

int Progress::countDone(const Plan& plan) const {
  int count = 0;
  for (int i = 0; i < plan.count(); ++i) count += isDone(plan.reading(i).key) ? 1 : 0;
  return count;
}

bool Progress::isLessonDone(const int32_t day) const { return std::binary_search(lessons.begin(), lessons.end(), day); }

void Progress::setLessonDone(const int32_t day, const bool done) {
  const auto place = std::lower_bound(lessons.begin(), lessons.end(), day);
  const bool found = place != lessons.end() && *place == day;
  if (done && !found) lessons.insert(place, day);
  if (!done && found) lessons.erase(place);
}

void Progress::write(JsonDocument& doc) const {
  doc["version"] = VERSION;
  if (start >= 0) doc["start"] = dateText(start);
  const JsonArray done = doc["done"].to<JsonArray>();
  const JsonArray started = doc["started"].to<JsonArray>();
  for (const Entry& entry : entries) {
    if (!entry.done && entry.passages == 0) continue;
    const JsonArray item = (entry.done ? done : started).add<JsonArray>();
    item.add(entry.key.week);
    item.add(entry.key.day);
    if (!entry.done) {
      item.add(entry.passages);
    } else if (entry.day != NO_DAY) {
      item.add(dateText(entry.day));
    }
  }
  const JsonArray dates = doc["lessons"].to<JsonArray>();
  for (const int32_t day : lessons) dates.add(dateText(day));
}

bool Progress::read(JsonVariantConst doc) {
  entries.clear();
  lessons.clear();
  start = -1;
  if (!doc["version"].is<int>() || doc["version"].as<int>() != VERSION) return false;
  const DayNumber saved = parseDate(doc["start"] | "");
  // Weeks began on the day before, a Sunday, when the first plans were started.
  if (saved != NO_DAY) start = mondayOf(saved + 1);
  Key key;
  for (JsonVariantConst item : doc["started"].as<JsonArrayConst>()) {
    const int passages = item[2] | 0;
    if (!readKey(item, key) || passages <= 0 || passages >= 1 << MAX_PASSAGES) continue;
    at(key).passages = static_cast<uint8_t>(passages);
  }
  for (JsonVariantConst item : doc["done"].as<JsonArrayConst>()) {
    if (readKey(item, key)) setDone(key, true, parseDate(item[2] | ""));
  }
  for (JsonVariantConst item : doc["lessons"].as<JsonArrayConst>()) {
    const DayNumber day = parseDate(item | "");
    if (day != NO_DAY) setLessonDone(day, true);
  }
  return true;
}

}  // namespace readingplan
