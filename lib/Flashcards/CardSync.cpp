#include "CardSync.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

#include "AnswerLog.h"
#include "CardFile.h"

namespace flashcards {
namespace {

constexpr int HTTP_OK = 200;

std::string_view trimmed(std::string_view text) {
  constexpr std::string_view SPACES = " \t\r\n";
  const size_t first = text.find_first_not_of(SPACES);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(SPACES) - first + 1);
}

bool isPrintable(const std::string_view text) {
  return std::all_of(text.begin(), text.end(), [](const char c) { return c > ' ' && c < 0x7F; });
}

SyncStatus statusOf(const int http) {
  if (http == HTTP_OK) return SyncStatus::Ok;
  if (http == 0) return SyncStatus::NoReply;
  return http == 401 || http == 403 ? SyncStatus::WrongToken : SyncStatus::ServiceError;
}

bool hasAnswers(const char* path) {
  HalFile log;
  if (!Storage.exists(path) || !Storage.openFileForRead("CARDS", path, log)) return false;
  const bool hasRecords = log.fileSize64() >= sizeof(AnswerLogHeader) + sizeof(AnswerRecord);
  log.close();
  return hasRecords;
}

SyncStatus sendAnswers(CardService& service, AnswerLog& log, const char* path) {
  // Before the log is marked as sent, because that ends undo.
  if (hasAnswers(path) && !service.connect()) return SyncStatus::NoReply;
  LogBytes bytes;
  if (!log.readForUpload(bytes)) return SyncStatus::StorageError;
  if (bytes.length == 0) return SyncStatus::Ok;
  const int http = service.sendAnswers(bytes.data.get(), bytes.length);
  LOG_INF("CARDS", "Sent %u bytes of answers: HTTP %d", static_cast<unsigned>(bytes.length), http);
  return statusOf(http);
}

// Fetches a card file and checks all of it. `setId` is the new file's.
SyncStatus fetchCards(CardService& service, const char* path, uint32_t& setId) {
  bool saved = true;
  const int http = service.fetchCards(path, saved);
  LOG_INF("CARDS", "Fetched cards: HTTP %d", http);
  if (!saved) return SyncStatus::StorageError;
  if (const SyncStatus status = statusOf(http); status != SyncStatus::Ok) return status;

  CardFile cards;
  CardFileStatus file = cards.open(path);
  if (file == CardFileStatus::Ok) file = cards.verifyChecksum();
  setId = cards.header().setId;
  cards.close();
  switch (file) {
    case CardFileStatus::Ok:
      return SyncStatus::Ok;
    case CardFileStatus::OutOfMemory:
      return SyncStatus::OutOfMemory;
    case CardFileStatus::Missing:
    case CardFileStatus::Unreadable:
      return SyncStatus::StorageError;
    default:
      return SyncStatus::BadCards;
  }
}

}  // namespace

std::string normalizeServiceUrl(const std::string_view typed, const bool allowHttp) {
  constexpr std::string_view HTTPS = "https://";
  constexpr std::string_view HTTP = "http://";
  std::string_view url = trimmed(typed);
  std::string_view scheme = HTTPS;
  if (url.starts_with(HTTPS)) {
    url.remove_prefix(HTTPS.size());
  } else if (url.starts_with(HTTP)) {
    if (!allowHttp) return {};
    scheme = HTTP;
    url.remove_prefix(HTTP.size());
  }
  while (url.ends_with('/')) url.remove_suffix(1);
  const bool usable = !url.empty() && url.front() != '/' && isPrintable(url) &&
                      url.find_first_of("?#@") == std::string_view::npos && url.find("://") == std::string_view::npos;
  if (!usable) return {};
  std::string result(scheme);
  result += url;
  return result;
}

std::string normalizeToken(const std::string_view typed) {
  const std::string_view token = trimmed(typed);
  return isPrintable(token) ? std::string(token) : std::string();
}

SyncNeed syncNeed(const SyncPaths& paths, const uint32_t now) {
  if (hasAnswers(paths.answers)) return SyncNeed::Answers;
  CardFile cards;
  if (cards.open(paths.cards) != CardFileStatus::Ok) return SyncNeed::NewDay;
  const uint32_t firstDayStart = cards.header().firstDayStart;
  cards.close();
  return now >= firstDayStart && now - firstDayStart >= SECONDS_PER_DAY ? SyncNeed::NewDay : SyncNeed::None;
}

SyncStatus syncCards(CardService& service, const SyncPaths& paths) {
  AnswerLog log(paths.answers);
  if (const SyncStatus status = sendAnswers(service, log, paths.answers); status != SyncStatus::Ok) return status;

  uint32_t setId = 0;
  SyncStatus status = fetchCards(service, paths.newCards, setId);
  if (status == SyncStatus::Ok && !Storage.replaceFile(paths.newCards, paths.cards)) status = SyncStatus::StorageError;
  if (status != SyncStatus::Ok) {
    Storage.remove(paths.newCards);
    return status;
  }
  // A log left behind only means the same answers are sent again next time.
  if (!log.clear(setId)) {
    LOG_ERR("CARDS", "Could not clear the sent answers");
  }
  return SyncStatus::Ok;
}

}  // namespace flashcards
