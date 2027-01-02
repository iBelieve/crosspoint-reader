#pragma once

#include <PersistableStore.h>
#include <ServiceAccess.h>

// Address and token of the service that makes the card file. The token is
// obfuscated like the other saved credentials, and web requests cannot read the file.
class FlashcardSyncStore : public PersistableStore<FlashcardSyncStore>, public ServiceAccess {
  FlashcardSyncStore() = default;

  friend class PersistableStore<FlashcardSyncStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/flashcards.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

  bool getSyncOnSleep() const { return syncOnSleep; }
  void setSyncOnSleep(bool enabled) { syncOnSleep = enabled; }

 private:
  bool syncOnSleep = true;
};

#define FLASHCARD_SYNC_STORE FlashcardSyncStore::getInstance()
