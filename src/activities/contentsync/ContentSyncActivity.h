#pragma once

#include <ContentSync.h>

#include <string>

#include "activities/Activity.h"

// Joins WiFi and brings the files on the card up to date. Leaving restarts the
// reader, as every screen does that used WiFi, into Home, which may have new entries.
class ContentSyncActivity final : public Activity {
 public:
  ContentSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ContentSync", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return !finished; }

 private:
  class ReaderHost;

  void show(std::string text);
  bool isCancelled();

  std::string message;  // hold the RenderLock to change it
  bool finished = false;
  bool cancelled = false;
  unsigned long buttonReadAt = 0;
};
