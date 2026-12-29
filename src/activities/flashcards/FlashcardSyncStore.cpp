#if CROSSPOINT_FLASHCARDS

#include "FlashcardSyncStore.h"

#include <CardSync.h>
#include <ObfuscationUtils.h>

#include <utility>

namespace {
#ifdef SIMULATOR
constexpr bool ALLOW_HTTP = true;  // for a service on the same computer
#else
constexpr bool ALLOW_HTTP = false;
#endif
}  // namespace

void FlashcardSyncStore::toJson(JsonDocument& doc) const {
  doc["url"] = url;
  doc["syncOnSleep"] = syncOnSleep;
  doc["password_obf"] = obfuscation::obfuscateToBase64(token);
}

bool FlashcardSyncStore::fromJson(JsonVariantConst doc) {
  bool needsResave = false;
  setUrl(doc["url"] | "");
  syncOnSleep = doc["syncOnSleep"] | true;
  setToken(extractPassword(doc, needsResave));
  if (needsResave) requestResave();
  return true;
}

bool FlashcardSyncStore::isUsableUrl(const std::string& typed) {
  return typed.empty() || !flashcards::normalizeServiceUrl(typed, ALLOW_HTTP).empty();
}

bool FlashcardSyncStore::setUrl(const std::string& typed) {
  if (!isUsableUrl(typed)) return false;
  std::string changed = flashcards::normalizeServiceUrl(typed, ALLOW_HTTP);
  if (changed == url) return true;
  url = std::move(changed);
  token.clear();
  return true;
}

bool FlashcardSyncStore::isUsableToken(const std::string& typed) {
  return typed.empty() || !flashcards::normalizeToken(typed).empty();
}

bool FlashcardSyncStore::setToken(const std::string& typed) {
  if (!isUsableToken(typed)) return false;
  token = flashcards::normalizeToken(typed);
  return true;
}

#endif  // CROSSPOINT_FLASHCARDS
