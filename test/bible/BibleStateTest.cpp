#include <BibleState.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "TestIndex.h"

using namespace bible;

namespace {
JsonDocument json(const char* text) {
  JsonDocument doc;
  EXPECT_FALSE(deserializeJson(doc, text));
  return doc;
}

State parseState(const char* text) {
  const JsonDocument doc = json(text);
  return readState(doc.as<JsonVariantConst>());
}

SyncRecord synced(const bool moved = false, const int64_t at = 0) {
  SyncRecord record = findSyncRecord({}, "BSB", "acct", "doc");
  markSynced(record, "/old");
  if (moved) markMoved(record, at);
  return record;
}

SyncRecord fresh(const bool moved = false, const int64_t at = 0) {
  SyncRecord record = findSyncRecord({}, "BSB", "acct", "doc");
  if (moved) markMoved(record, at);
  return record;
}
}  // namespace

TEST(BibleState, RoundTrips) {
  JsonDocument doc;
  writeState({"BSB", "JHN", 3, false}, doc);
  const State state = readState(doc.as<JsonVariantConst>());
  EXPECT_EQ(state.bible, "BSB");
  EXPECT_EQ(state.book, "JHN");
  EXPECT_EQ(state.chapter, 3);
  EXPECT_FALSE(state.verseNumbers);
}

TEST(BibleState, VerseNumbersDefaultToOn) {
  EXPECT_TRUE(parseState(R"({"version":1})").verseNumbers);
  EXPECT_TRUE(parseState(R"({"version":1,"verseNumbers":"no"})").verseNumbers);
  EXPECT_TRUE(parseState(R"({"version":1,"verseNumbers":0})").verseNumbers);
  EXPECT_TRUE(parseState(R"({"version":2,"verseNumbers":false})").verseNumbers);
  EXPECT_TRUE(parseState("[]").verseNumbers);
  EXPECT_FALSE(parseState(R"({"version":1,"verseNumbers":false})").verseNumbers);
}

TEST(BibleState, RemembersThePlace) {
  const Index index = makeIndex(bookLine("GEN", 50) + bookLine("JHN", 21));
  State state;
  EXPECT_EQ(savedChapter(state, index), (Chapter{0, 1}));
  EXPECT_TRUE(rememberPlace(state, index, {1, 3}));
  EXPECT_FALSE(rememberPlace(state, index, {1, 3}));
  EXPECT_EQ(savedChapter(state, index), (Chapter{1, 3}));
  EXPECT_EQ(savedChapter({"X", "JHN", 99, true}, index), (Chapter{1, 21}));
  EXPECT_EQ(savedChapter({"X", "TOB", 2, true}, index), (Chapter{0, 1}));
  EXPECT_EQ(parseState(R"({"version":1,"book":"JHN","chapter":0})").chapter, 0);
}

TEST(BibleState, KnowsAPlaceFromAnotherVersion) {
  const Index index = makeIndex(bookLine("GEN", 50) + bookLine("JHN", 21));
  State state;
  rememberPlace(state, index, {1, 3});
  EXPECT_FALSE(isPlaceFromOtherVersion(state, index));
  state.placeBible = "OTHER";
  JsonDocument doc;
  writeState(state, doc);
  state = readState(doc.as<JsonVariantConst>());
  EXPECT_TRUE(isPlaceFromOtherVersion(state, index));
  EXPECT_TRUE(rememberPlace(state, index, {1, 3}));
  EXPECT_FALSE(isPlaceFromOtherVersion(state, index));
  state.placeBible = "OTHER";
  state.bible = "OTHER";
  EXPECT_FALSE(isPlaceFromOtherVersion(state, index));
  EXPECT_EQ(parseState(R"({"version":1,"bible":"BSB"})").placeBible, "BSB");
}

TEST(BibleSyncRecords, RoundTripAndMatch) {
  std::vector<SyncRecord> records;
  storeSyncRecord(records, synced(true, 1700000000));
  JsonDocument doc;
  writeSyncRecords(records, doc);
  const auto read = readSyncRecords(doc.as<JsonVariantConst>());
  ASSERT_EQ(read.size(), 1u);
  const SyncRecord found = findSyncRecord(read, "BSB", "acct", "doc");
  EXPECT_EQ(found.xpath, "/old");
  EXPECT_TRUE(found.moved);
  EXPECT_EQ(found.movedAt, 1700000000);
  for (const SyncRecord& other :
       {findSyncRecord(read, "BSB", "other", "doc"), findSyncRecord(read, "BSB", "acct", "other"),
        findSyncRecord(read, "KJV", "acct", "doc")}) {
    EXPECT_TRUE(other.xpath.empty());
    EXPECT_FALSE(other.moved);
  }
}

TEST(BibleSyncRecords, KeepsOnePerVersionAndDropsTheOldest) {
  std::vector<SyncRecord> records;
  for (int i = 0; i < 10; ++i) storeSyncRecord(records, findSyncRecord(records, std::to_string(i), "a", "d"));
  ASSERT_EQ(records.size(), MAX_SYNC_RECORDS);
  EXPECT_EQ(records.front().bible, "2");
  storeSyncRecord(records, findSyncRecord(records, "2", "a", "d"));
  EXPECT_EQ(records.size(), MAX_SYNC_RECORDS);
  EXPECT_EQ(records.back().bible, "2");
  SyncRecord record = synced(true, 5);
  markSynced(record, "/new");
  EXPECT_FALSE(record.moved);
  EXPECT_EQ(record.movedAt, 0);
}

TEST(BibleSyncRecords, MovesMadeSignedOutCountAfterSigningInAgain) {
  std::vector<SyncRecord> records;
  EXPECT_FALSE(markVersionMoved(records, "BSB", 200));
  EXPECT_TRUE(records.empty());
  storeSyncRecord(records, synced());
  EXPECT_FALSE(markVersionMoved(records, "KJV", 200));
  EXPECT_TRUE(markVersionMoved(records, "BSB", 200));
  const SyncRecord record = findSyncRecord(records, "BSB", "acct", "doc");
  EXPECT_EQ(record.movedAt, 200);
  EXPECT_EQ(decideSync(record, "/old", 100, false), SyncChoice::Upload);
}

TEST(BibleSync, DecidesManualSync) {
  EXPECT_EQ(decideSync(synced(true, 100), "/new", 50, true), SyncChoice::Nothing);
  // Only this device moved. The rule ignores direction, so a backward move uploads too.
  EXPECT_EQ(decideSync(synced(true, 100), "/old", 500, false), SyncChoice::Upload);
  EXPECT_EQ(decideSync(synced(true, 0), "/old", 0, false), SyncChoice::Upload);
  EXPECT_EQ(decideSync(synced(), "/new", 50, false), SyncChoice::Apply);
  EXPECT_EQ(decideSync(synced(), "/old", 50, false), SyncChoice::Nothing);
  EXPECT_EQ(decideSync(fresh(), "/new", 50, false), SyncChoice::Ask);
  EXPECT_EQ(decideSync(fresh(), "/new", 50, true), SyncChoice::Nothing);
  for (const auto make : {synced, fresh}) {
    EXPECT_EQ(decideSync(make(true, 200), "/new", 100, false), SyncChoice::Upload);
    EXPECT_EQ(decideSync(make(true, 100), "/new", 200, false), SyncChoice::Apply);
    EXPECT_EQ(decideSync(make(true, 100), "/new", 100, false), SyncChoice::Ask);
    EXPECT_EQ(decideSync(make(true, 0), "/new", 100, false), SyncChoice::Ask);
    EXPECT_EQ(decideSync(make(true, 100), "/new", 0, false), SyncChoice::Ask);
  }
}

TEST(BibleSync, DecidesSleepSync) {
  EXPECT_EQ(decideSleepSync(synced(true, 100), "/here", "/here", 50), SyncChoice::Nothing);
  EXPECT_EQ(decideSleepSync(synced(true, 100), "/here", "/old", 50), SyncChoice::Upload);
  EXPECT_EQ(decideSleepSync(synced(), "/here", "/new", 50), SyncChoice::Apply);
  EXPECT_EQ(decideSleepSync(fresh(), "/here", "/new", 50), SyncChoice::Ask);
  EXPECT_EQ(decideSleepSync(synced(true, 200), "/here", "/new", 100), SyncChoice::Upload);
  EXPECT_EQ(decideSleepSync(fresh(true, 100), "/here", "/new", 200), SyncChoice::Apply);
  EXPECT_EQ(decideSleepSync(fresh(true, 0), "/here", "/new", 200), SyncChoice::Ask);
}

TEST(BibleSync, PrefersTheNewerRecord) {
  EXPECT_TRUE(preferAlternate(100, 200));
  EXPECT_FALSE(preferAlternate(200, 100));
  EXPECT_FALSE(preferAlternate(100, 100));
}
