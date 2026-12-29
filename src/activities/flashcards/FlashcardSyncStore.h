#pragma once

#include <PersistableStore.h>

#include <string>

// Address and token of the service that makes the card file. The token is
// obfuscated like the other saved credentials, and web requests cannot read the file.
class FlashcardSyncStore : public PersistableStore<FlashcardSyncStore> {
  FlashcardSyncStore() = default;

  friend class PersistableStore<FlashcardSyncStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/flashcards.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);

  const std::string& getUrl() const { return url; }
  const std::string& getToken() const { return token; }
  bool getSyncOnSleep() const { return syncOnSleep; }
  bool isSet() const { return !url.empty() && !token.empty(); }

  // Anything that cannot be used is stored as empty.
  // A new address also drops the token, so that nobody on the network can have it
  // sent to themselves by changing the address in the web settings.
  void setUrl(const std::string& typed);
  void setToken(const std::string& typed);
  void setSyncOnSleep(bool enabled) { syncOnSleep = enabled; }

 private:
  std::string url;
  std::string token;
  bool syncOnSleep = true;
};

#define FLASHCARD_SYNC_STORE FlashcardSyncStore::getInstance()
