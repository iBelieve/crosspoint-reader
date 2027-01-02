#pragma once

#include <PersistableStore.h>
#include <ServiceAccess.h>

// Address and token of the service that has the Bibles, plans and devotionals. The
// token is obfuscated like the other saved credentials, and web requests cannot read the file.
class ContentSyncStore : public PersistableStore<ContentSyncStore>, public ServiceAccess {
  ContentSyncStore() = default;

  friend class PersistableStore<ContentSyncStore>;

 public:
  static const char* getFilePath() { return "/.crosspoint/content-sync.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
};

#define CONTENT_SYNC_STORE ContentSyncStore::getInstance()
