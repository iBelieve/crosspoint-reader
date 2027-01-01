#if CROSSPOINT_BIBLE

#include "BibleStore.h"

#include <KOReaderCredentialStore.h>
#include <Logging.h>
#include <PersistableStore.h>

#include <utility>
#include <vector>

#include "sync/SyncEngine.h"
#include "sync/SyncRequest.h"

namespace {
constexpr char STATE_PATH[] = "/.crosspoint/bible.json";
constexpr char SYNC_PATH[] = "/.crosspoint/bible-sync.json";

bible::State saved;
bool loaded = false;

void write(const char* path, const JsonDocument& doc) {
  if (!PersistableStoreBase::writeDocToFile(path, doc)) LOG_ERR("BIBLE", "Could not save %s", path);
}

void saveState() {
  JsonDocument doc;
  bible::writeState(saved, doc);
  write(STATE_PATH, doc);
}

std::vector<bible::SyncRecord> loadRecords() {
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(SYNC_PATH, doc)) return {};
  return bible::readSyncRecords(doc.as<JsonVariantConst>());
}

void saveRecords(const std::vector<bible::SyncRecord>& records) {
  JsonDocument doc;
  bible::writeSyncRecords(records, doc);
  write(SYNC_PATH, doc);
}

void saveRecord(std::vector<bible::SyncRecord>& records, bible::SyncRecord record) {
  bible::storeSyncRecord(records, std::move(record));
  saveRecords(records);
}

bible::SyncRecord recordFor(const std::string_view bible, const std::string_view document) {
  return bible::findSyncRecord(loadRecords(), bible, SyncRequest::account(), document);
}
}  // namespace

const bible::State& bibleStore::state() {
  if (!loaded) {
    loaded = true;
    JsonDocument doc;
    if (PersistableStoreBase::readDocFromFile(STATE_PATH, doc)) saved = bible::readState(doc.as<JsonVariantConst>());
  }
  return saved;
}

void bibleStore::rememberPlace(const bible::Index& index, const bible::Chapter at) {
  state();
  if (bible::rememberPlace(saved, index, at)) saveState();
}

void bibleStore::rememberVersion(const std::string_view id) {
  state();
  if (saved.bible == id) return;
  saved.bible = id;
  saveState();
}

void bibleStore::setVerseNumbers(const bool shown) {
  state();
  saved.verseNumbers = shown;
  saveState();
}

void bibleStore::noteMoved(const std::string_view bible, const std::string& path, const int64_t now) {
  if (!KOREADER_STORE.hasCredentials()) {
    auto records = loadRecords();
    if (bible::markVersionMoved(records, bible, now)) saveRecords(records);
    return;
  }
  const std::string document = syncEngine::documentId(path);
  if (document.empty()) return;
  auto records = loadRecords();
  auto record = bible::findSyncRecord(records, bible, SyncRequest::account(), document);
  bible::markMoved(record, now);
  saveRecord(records, std::move(record));
}

bible::SyncChoice bibleStore::decide(const std::string_view bible, const std::string_view document,
                                     const std::string_view remoteXpath, const int64_t remoteTime, const bool same) {
  return bible::decideSync(recordFor(bible, document), remoteXpath, remoteTime, same);
}

bible::SyncChoice bibleStore::decideOnSleep(const std::string_view bible, const std::string_view document,
                                            const std::string_view localXpath, const std::string_view remoteXpath,
                                            const int64_t remoteTime) {
  return bible::decideSleepSync(recordFor(bible, document), localXpath, remoteXpath, remoteTime);
}

void bibleStore::noteSynced(const std::string_view bible, const std::string_view document,
                            const std::string_view xpath) {
  auto records = loadRecords();
  auto record = bible::findSyncRecord(records, bible, SyncRequest::account(), document);
  if (!record.moved && record.xpath == xpath) return;
  bible::markSynced(record, xpath);
  saveRecord(records, std::move(record));
}

#endif  // CROSSPOINT_BIBLE
