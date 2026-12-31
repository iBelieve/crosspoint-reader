#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace flashcards {

// Makes "https://host[:port][/path]" from what was typed, or "" if it cannot be
// used. Plain http is refused unless `allowHttp`: it would show the token to the network.
std::string normalizeServiceUrl(std::string_view typed, bool allowHttp);
// Drops surrounding spaces. "" if what is left cannot go in a request header.
std::string normalizeToken(std::string_view typed);

// The two calls of the homelab service. Each returns the HTTP status, or 0 when
// there was no complete reply.
class CardService {
 public:
  virtual ~CardService() = default;
  // Optional before a call: false if the service cannot be reached.
  virtual bool connect() = 0;
  virtual int sendAnswers(const uint8_t* log, size_t bytes) = 0;
  // Saves the reply body as `path`. `saved` is false if the SD card failed.
  virtual int fetchCards(const char* path, bool& saved) = 0;
};

enum class SyncStatus : uint8_t { Ok, NoReply, WrongToken, ServiceError, BadCards, StorageError, OutOfMemory };

struct SyncPaths {
  const char* cards;
  const char* newCards;
  const char* answers;
};

enum class SyncNeed : uint8_t {
  None,
  NewDay,   // the cards are from an earlier study day, or missing
  Answers,  // there are answers to send
};
// `now` is in Unix seconds, or 0 if the time is not known.
SyncNeed syncNeed(const SyncPaths& paths, uint32_t now);

// Sends the answers, then replaces the card file. No file at `paths` may be open.
// The answers are kept until a checked new card file is in place, so stopping
// at any point loses nothing: the service ignores an answer it already has.
SyncStatus syncCards(CardService& service, const SyncPaths& paths);

}  // namespace flashcards
