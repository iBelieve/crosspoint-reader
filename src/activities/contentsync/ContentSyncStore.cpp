#if CROSSPOINT_BIBLE

#include "ContentSyncStore.h"

#include <ObfuscationUtils.h>

void ContentSyncStore::toJson(JsonDocument& doc) const {
  doc["url"] = getUrl();
  doc["password_obf"] = obfuscation::obfuscateToBase64(getToken());
}

bool ContentSyncStore::fromJson(JsonVariantConst doc) {
  bool needsResave = false;
  setUrl(doc["url"] | "");
  setToken(extractPassword(doc, needsResave));
  if (needsResave) requestResave();
  return true;
}

#endif  // CROSSPOINT_BIBLE
