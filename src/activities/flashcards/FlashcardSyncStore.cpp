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

void FlashcardSyncStore::setUrl(const std::string& typed) {
  std::string changed = flashcards::normalizeServiceUrl(typed, ALLOW_HTTP);
  if (changed == url) return;
  url = std::move(changed);
  token.clear();
}

void FlashcardSyncStore::setToken(const std::string& typed) { token = flashcards::normalizeToken(typed); }

#endif  // CROSSPOINT_FLASHCARDS
