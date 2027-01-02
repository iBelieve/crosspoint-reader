#pragma once

#include <CardSync.h>

#include "activities/Activity.h"

// Joins WiFi, sends the saved answers and fetches new cards. Leaving restarts
// the reader into the deck list, as every screen does that used WiFi.
class FlashcardSyncActivity final : public Activity {
 public:
  FlashcardSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("FlashcardSync", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return !finished; }

 private:
  bool sync();  // true if it was cancelled

  bool finished = false;
  flashcards::SyncStatus status = flashcards::SyncStatus::Ok;
};
