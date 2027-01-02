#if CROSSPOINT_BIBLE

#include "ReadingPlanStore.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <PersistableStore.h>

#include <ctime>
#include <utility>

#include "activities/devotional/DevotionalReaderHooks.h"

namespace {
constexpr char PLAN_PATH[] = "/Bibles/reading-plan.txt";
constexpr char LECTIONARY_PATH[] = "/Bibles/lectionary.txt";
constexpr char PLACE_PATH[] = "/.crosspoint/reading-plan.json";
constexpr int PLACE_VERSION = 1;
constexpr size_t READ_SIZE = 1024;

// A progress file from later firmware must not be replaced.
bool progressWritable = false;

// Calls `take` for each line until it returns false. False when the file could not be read to the end.
template <typename Take>
bool readLines(const char* path, Take take) {
  HalFile file;
  if (!Storage.openFileForRead("PLAN", path, file)) return false;
  if (file.size() > readingplan::MAX_FILE_BYTES) {
    LOG_ERR("PLAN", "%s is too large", path);
    return false;
  }
  const auto buffer = makeUniqueNoThrow<char[]>(READ_SIZE);
  if (!buffer) {
    LOG_ERR("PLAN", "OOM: line buffer");
    return false;
  }
  std::string line;
  line.reserve(readingplan::MAX_LINE_BYTES);
  size_t left = file.size();
  while (left > 0) {
    const int count = file.read(buffer.get(), READ_SIZE);
    if (count <= 0) return false;
    left -= static_cast<size_t>(count);
    for (int i = 0; i < count; ++i) {
      if (buffer[i] != '\n') {
        line.push_back(buffer[i]);
        continue;
      }
      if (!take(line)) return false;
      line.clear();
    }
  }
  return line.empty() || take(line);
}

std::string progressPath(const readingplan::Guide& guide) { return "/.crosspoint/plan-" + guide.plan.id() + ".json"; }

bool isEmptyFile(const std::string& path) {
  HalFile file;
  return Storage.openFileForRead("PLAN", path, file) && file.size() == 0;
}

// Keeps a damaged file, which may still be read by hand, beside any earlier ones.
bool setAside(const std::string& path) {
  constexpr int MAX_KEPT = 9;
  for (int i = 1; i <= MAX_KEPT; ++i) {
    const std::string bad = path + ".bad" + std::to_string(i);
    if (!Storage.exists(bad.c_str())) return Storage.rename(path.c_str(), bad.c_str());
  }
  return Storage.remove(path.c_str());
}

void loadProgress(readingplan::Guide& guide) {
  const std::string path = progressPath(guide);
  const std::string temp = path + ".tmp";
  // A save stopped between its two last steps leaves only the new file, under its temporary name.
  if (!Storage.exists(path.c_str()) && Storage.exists(temp.c_str())) Storage.rename(temp.c_str(), path.c_str());
  progressWritable = true;
  if (!Storage.exists(path.c_str())) return;
  JsonDocument doc;
  const String json = Storage.readFile(path.c_str());
  const DeserializationError error = deserializeJson(doc, json);
  if (error) {
    LOG_ERR("PLAN", "Could not read %s: %s", path.c_str(), error.c_str());
    // An empty result may be a passing card error, so the file stays and nothing is saved over it.
    progressWritable = false;
    if ((json.isEmpty() && !isEmptyFile(path)) || error == DeserializationError::NoMemory) return;
    progressWritable = setAside(path);
    return;
  }
  progressWritable = guide.progress.read(doc.as<JsonVariantConst>());
  if (!progressWritable) LOG_ERR("PLAN", "%s has an unknown version", path.c_str());
}

// Adds the lessons to `guide`, unless it is null. False when the file is not valid.
bool readLessons(const char* path, readingplan::Guide* guide) {
  bool started = false;
  readingplan::Lesson lesson;
  const bool ok = readLines(path, [&](const std::string& line) {
    if (!started) return started = readingplan::isLectionaryHeader(line);
    if (line.empty() || line == "\r") return true;
    if (!readingplan::parseLesson(line, lesson)) return false;
    if (guide) guide->addLesson(lesson);
    return true;
  });
  return ok && started;
}

bool readPlan(const char* path, readingplan::Plan& plan) {
  int lines = 0;
  const bool read = readLines(path, [&](const std::string& line) {
    ++lines;
    return plan.addLine(line) == readingplan::PlanStatus::Ok;
  });
  if (read && plan.finish() == readingplan::PlanStatus::Ok) return true;
  LOG_ERR("PLAN", "%s is not valid, line %d", path, lines);
  return false;
}

void loadLessons(readingplan::Guide& guide) {
  if (guide.progress.start < 0 || !Storage.exists(LECTIONARY_PATH)) return;
  if (readLessons(LECTIONARY_PATH, &guide)) return;
  LOG_ERR("PLAN", "%s is not valid", LECTIONARY_PATH);
  guide.lessons.clear();
}

std::unique_ptr<readingplan::Guide> loadPlan() {
  auto guide = makeUniqueNoThrow<readingplan::Guide>();
  if (!guide) {
    LOG_ERR("PLAN", "OOM: plan");
    return nullptr;
  }
  if (!readPlan(PLAN_PATH, guide->plan)) return nullptr;
  guide->today = devotionalReader::today();
  loadProgress(*guide);
  return guide;
}
}  // namespace

bool planStore::isReadable(const std::string& path, const char* file) {
  if (path == LECTIONARY_PATH) return readLessons(file, nullptr);
  if (path != PLAN_PATH) return true;
  const auto plan = makeUniqueNoThrow<readingplan::Plan>();
  if (!plan) LOG_ERR("PLAN", "OOM: plan");
  return plan && readPlan(file, *plan);
}

bool planStore::installed() { return Storage.exists(PLAN_PATH); }

bool planStore::isUpToDate() {
  const unsigned long started = millis();
  const auto guide = loadPlan();
  // Only a Sunday has lectionary readings to finish.
  if (guide && guide->today != readingplan::NO_DAY && guide->today == readingplan::sundayOf(guide->today)) {
    loadLessons(*guide);
  }
  const bool upToDate = guide && guide->isUpToDate();
  LOG_INF("PLAN", "%s in %lu ms", upToDate ? "Up to date" : "Reading due", millis() - started);
  return upToDate;
}

std::unique_ptr<readingplan::Guide> planStore::load() {
  const unsigned long started = millis();
  auto guide = loadPlan();
  if (!guide) return nullptr;
  if (guide->begin()) save(*guide);
  loadLessons(*guide);
  LOG_INF("PLAN", "Loaded %d readings and %u Sundays in %lu ms", guide->plan.count(),
          static_cast<unsigned>(guide->lessons.size()), millis() - started);
  return guide;
}

void planStore::refreshToday(readingplan::Guide& guide) {
  const readingplan::DayNumber today = devotionalReader::today();
  if (today != readingplan::NO_DAY) guide.today = today;  // the clock may fail to answer once
}

bool planStore::save(const readingplan::Guide& guide) {
  if (!progressWritable) return false;
  const std::string path = progressPath(guide);
  const std::string temp = path + ".tmp";
  JsonDocument doc;
  guide.progress.write(doc);
  if (doc.overflowed() || !PersistableStoreBase::writeDocToFile(temp.c_str(), doc)) return false;
  // SdFat does not rename over a file. loadProgress() finishes the job if the power fails here.
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
  if (Storage.rename(temp.c_str(), path.c_str())) return true;
  LOG_ERR("PLAN", "Could not replace %s", path.c_str());
  return false;
}

planStore::Place planStore::loadPlace() {
  Place place;
  JsonDocument doc;
  if (!Storage.exists(PLACE_PATH) || !PersistableStoreBase::readDocFromFile(PLACE_PATH, doc)) return place;
  const int week = doc["week"] | 0;
  const int day = doc["day"] | 0;
  if ((doc["version"] | 0) != PLACE_VERSION || week < 1 || week > readingplan::MAX_WEEKS || day < 1 ||
      day > readingplan::SUNDAY) {
    return place;
  }
  place.plan = doc["plan"] | "";
  place.bible = doc["bible"] | "";
  place.key = {static_cast<uint8_t>(week), static_cast<uint8_t>(day)};
  place.passage = doc["passage"] | 0;
  place.spine = doc["spine"] | 0;
  place.page = doc["page"] | 0;
  place.pageCount = doc["pages"] | 0;
  if (doc["offset"].is<uint32_t>()) place.offset = doc["offset"].as<uint32_t>();
  place.open = doc["open"] | false;
  return place;
}

bool planStore::savePlace(const Place& place) {
  JsonDocument doc;
  doc["version"] = PLACE_VERSION;
  doc["plan"] = place.plan;
  doc["bible"] = place.bible;
  doc["week"] = place.key.week;
  doc["day"] = place.key.day;
  doc["passage"] = place.passage;
  doc["spine"] = place.spine;
  doc["page"] = place.page;
  doc["pages"] = place.pageCount;
  if (place.offset) doc["offset"] = *place.offset;
  doc["open"] = place.open;
  return PersistableStoreBase::writeDocToFile(PLACE_PATH, doc);
}

#endif  // CROSSPOINT_BIBLE
