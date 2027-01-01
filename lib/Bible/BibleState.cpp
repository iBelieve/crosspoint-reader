#include "BibleState.h"

#include <algorithm>
#include <utility>

namespace bible {

namespace {
constexpr int STATE_VERSION = 1;
constexpr int SYNC_VERSION = 1;

bool hasVersion(JsonVariantConst doc, const int version) {
  return doc["version"].is<int>() && doc["version"].as<int>() == version;
}
}  // namespace

void writeState(const State& state, JsonDocument& doc) {
  doc["version"] = STATE_VERSION;
  doc["bible"] = state.bible;
  doc["book"] = state.book;
  doc["chapter"] = state.chapter;
  if (!state.placeBible.empty() && state.placeBible != state.bible) doc["placeBible"] = state.placeBible;
  doc["verseNumbers"] = state.verseNumbers;
}

State readState(JsonVariantConst doc) {
  State state;
  if (!hasVersion(doc, STATE_VERSION)) return state;
  const std::string_view id = doc["bible"] | "";
  const std::string_view book = doc["book"] | "";
  if (id.size() <= MAX_ID_BYTES) state.bible = id;
  const std::string_view placeId = doc["placeBible"] | "";
  state.placeBible = !placeId.empty() && placeId.size() <= MAX_ID_BYTES ? std::string(placeId) : state.bible;
  if (book.size() == 3 && doc["chapter"].is<int>()) {
    const int chapter = doc["chapter"].as<int>();
    if (chapter >= 1 && chapter <= MAX_CHAPTERS) {
      state.book = book;
      state.chapter = chapter;
    }
  }
  state.verseNumbers = doc["verseNumbers"].is<bool>() ? doc["verseNumbers"].as<bool>() : true;
  return state;
}

Chapter savedChapter(const State& state, const Index& index) {
  const int book = index.findBook(state.book);
  if (book < 0 || state.chapter < 1) return {};
  return {book, std::min(state.chapter, index.chapters(book))};
}

bool isPlaceFromOtherVersion(const State& state, const Index& index) {
  return state.bible == index.id() && state.placeBible != index.id() && index.findBook(state.book) >= 0;
}

bool rememberPlace(State& state, const Index& index, const Chapter at) {
  if (state.bible == index.id() && state.placeBible == index.id() && state.book == index.code(at.book) &&
      state.chapter == at.chapter) {
    return false;
  }
  state.bible = index.id();
  state.placeBible = index.id();
  state.book = index.code(at.book);
  state.chapter = at.chapter;
  return true;
}

std::vector<SyncRecord> readSyncRecords(JsonVariantConst doc) {
  std::vector<SyncRecord> records;
  if (!hasVersion(doc, SYNC_VERSION)) return records;
  for (JsonObjectConst obj : doc["records"].as<JsonArrayConst>()) {
    if (records.size() >= MAX_SYNC_RECORDS) break;
    SyncRecord record;
    record.bible = obj["bible"] | "";
    record.account = obj["account"] | "";
    record.document = obj["document"] | "";
    record.xpath = obj["xpath"] | "";
    record.moved = obj["moved"] | false;
    record.movedAt = obj["movedAt"] | static_cast<int64_t>(0);
    if (!record.bible.empty()) records.push_back(std::move(record));
  }
  return records;
}

void writeSyncRecords(const std::vector<SyncRecord>& records, JsonDocument& doc) {
  doc["version"] = SYNC_VERSION;
  JsonArray array = doc["records"].to<JsonArray>();
  for (const auto& record : records) {
    JsonObject obj = array.add<JsonObject>();
    obj["bible"] = record.bible;
    obj["account"] = record.account;
    obj["document"] = record.document;
    obj["xpath"] = record.xpath;
    obj["moved"] = record.moved;
    obj["movedAt"] = record.movedAt;
  }
}

SyncRecord findSyncRecord(const std::vector<SyncRecord>& records, const std::string_view bible,
                          const std::string_view account, const std::string_view document) {
  for (const auto& record : records) {
    if (record.bible == bible && record.account == account && record.document == document) return record;
  }
  SyncRecord record;
  record.bible = bible;
  record.account = account;
  record.document = document;
  return record;
}

void storeSyncRecord(std::vector<SyncRecord>& records, SyncRecord record) {
  records.erase(std::remove_if(records.begin(), records.end(),
                               [&record](const SyncRecord& r) { return r.bible == record.bible; }),
                records.end());
  while (records.size() >= MAX_SYNC_RECORDS) records.erase(records.begin());
  records.push_back(std::move(record));
}

void markMoved(SyncRecord& record, const int64_t now) {
  record.moved = true;
  record.movedAt = std::max<int64_t>(now, 0);
}

bool markVersionMoved(std::vector<SyncRecord>& records, const std::string_view bible, const int64_t now) {
  const auto record =
      std::find_if(records.begin(), records.end(), [bible](const SyncRecord& r) { return r.bible == bible; });
  if (record == records.end()) return false;
  markMoved(*record, now);
  return true;
}

void markSynced(SyncRecord& record, const std::string_view xpath) {
  record.xpath = xpath;
  record.moved = false;
  record.movedAt = 0;
}

SyncChoice decideSync(const SyncRecord& record, const std::string_view remoteXpath, const int64_t remoteTime,
                      const bool same) {
  if (same) return SyncChoice::Nothing;
  const bool known = !record.xpath.empty();
  const bool remoteChanged = !known || remoteXpath != record.xpath;
  // Moves made before sync was set up are not recorded, so a first sync must not replace the place unasked.
  if (!record.moved && !known) return SyncChoice::Ask;
  if (!record.moved) return remoteChanged ? SyncChoice::Apply : SyncChoice::Nothing;
  if (!remoteChanged) return SyncChoice::Upload;
  if (record.movedAt <= 0 || remoteTime <= 0 || record.movedAt == remoteTime) return SyncChoice::Ask;
  return record.movedAt > remoteTime ? SyncChoice::Upload : SyncChoice::Apply;
}

SyncChoice decideSleepSync(const SyncRecord& record, const std::string_view localXpath,
                           const std::string_view remoteXpath, const int64_t remoteTime) {
  return decideSync(record, remoteXpath, remoteTime, localXpath == remoteXpath);
}

bool preferAlternate(const int64_t primaryTime, const int64_t alternateTime) { return alternateTime > primaryTime; }

}  // namespace bible
