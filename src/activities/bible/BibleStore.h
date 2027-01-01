#pragma once

#include <BibleState.h>

#include <cstdint>
#include <string>
#include <string_view>

// /.crosspoint/bible.json and /.crosspoint/bible-sync.json.
namespace bibleStore {

// Loaded on first use.
const bible::State& state();
void rememberPlace(const bible::Index& index, bible::Chapter at);
// The version that opens next, without moving the place saved for the Bible.
void rememberVersion(std::string_view id);
void setVerseNumbers(bool shown);

// Sync records for the configured account. `document` is the id progress syncs under.
// Signed out, a move is noted in the version's existing record, for the next sign-in.
void noteMoved(std::string_view bible, const std::string& path, int64_t now);
bible::SyncChoice decide(std::string_view bible, std::string_view document, std::string_view remoteXpath,
                         int64_t remoteTime, bool same);
bible::SyncChoice decideOnSleep(std::string_view bible, std::string_view document, std::string_view localXpath,
                                std::string_view remoteXpath, int64_t remoteTime);
void noteSynced(std::string_view bible, std::string_view document, std::string_view xpath);

}  // namespace bibleStore
