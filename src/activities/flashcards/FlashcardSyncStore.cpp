#if CROSSPOINT_FLASHCARDS

#include "FlashcardSyncStore.h"

#include <ObfuscationUtils.h>

void FlashcardSyncStore::toJson(JsonDocument& doc) const {
  doc["url"] = getUrl();
  doc["syncOnSleep"] = syncOnSleep;
  doc["password_obf"] = obfuscation::obfuscateToBase64(getToken());
}

bool FlashcardSyncStore::fromJson(JsonVariantConst doc) {
  bool needsResave = false;
  setUrl(doc["url"] | "");
  syncOnSleep = doc["syncOnSleep"] | true;
  setToken(extractPassword(doc, needsResave));
  if (needsResave) requestResave();
  return true;
}

#endif  // CROSSPOINT_FLASHCARDS
