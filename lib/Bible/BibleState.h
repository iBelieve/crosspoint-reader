#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "BibleIndex.h"

// What the Bible reader saves between sessions. See docs/bible-format.md.
namespace bible {

struct State {
  std::string bible;
  std::string book;
  int chapter = 0;
  bool verseNumbers = true;
  std::string placeBible;  // the version that saved book and chapter
};

void writeState(const State& state, JsonDocument& doc);
// Missing or invalid fields keep their defaults.
State readState(JsonVariantConst doc);
// The saved chapter in `index`, or its first chapter.
Chapter savedChapter(const State& state, const Index& index);
// True when `index` is the version to open, but the place was saved in another one.
bool isPlaceFromOtherVersion(const State& state, const Index& index);
// True when the state changed.
bool rememberPlace(State& state, const Index& index, Chapter at);

inline constexpr size_t MAX_SYNC_RECORDS = 8;

struct SyncRecord {
  std::string bible;
  std::string account;
  std::string document;
  std::string xpath;  // the server's position at the last sync; empty before the first
  bool moved = false;
  int64_t movedAt = 0;  // Unix seconds; 0 when unknown
};

std::vector<SyncRecord> readSyncRecords(JsonVariantConst doc);
void writeSyncRecords(const std::vector<SyncRecord>& records, JsonDocument& doc);

// The record for this version, account, and document. Another account's or document's
// record counts as absent, which gives an empty record with these names.
SyncRecord findSyncRecord(const std::vector<SyncRecord>& records, std::string_view bible, std::string_view account,
                          std::string_view document);
// Replaces the version's record and drops the oldest beyond MAX_SYNC_RECORDS.
void storeSyncRecord(std::vector<SyncRecord>& records, SyncRecord record);
void markMoved(SyncRecord& record, int64_t now);
// For a move made while signed out. False when the version has no record.
bool markVersionMoved(std::vector<SyncRecord>& records, std::string_view bible, int64_t now);
void markSynced(SyncRecord& record, std::string_view xpath);

enum class SyncChoice : uint8_t { Upload, Apply, Nothing, Ask };

// For a server that holds a position. `same` says it is the local one.
SyncChoice decideSync(const SyncRecord& record, std::string_view remoteXpath, int64_t remoteTime, bool same);
// Sync On Sleep never moves the local position, so it only uploads or leaves things.
SyncChoice decideSleepSync(const SyncRecord& record, std::string_view localXpath, std::string_view remoteXpath,
                           int64_t remoteTime);
bool preferAlternate(int64_t primaryTime, int64_t alternateTime);

}  // namespace bible
