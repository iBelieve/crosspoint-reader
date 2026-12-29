#pragma once

#include <array>

#include "activities/UiListActivity.h"

// Where to sync flashcards. The web settings page has the same two settings,
// which is the easier way to enter the token.
class FlashcardSyncSettingsActivity final : public UiListActivity {
 public:
  FlashcardSyncSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("FlashcardSyncSettings", renderer, mappedInput) {}

  void onEnter() override;

 private:
  int listCount() const override { return static_cast<int>(items.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  void updateRows();  // hold the RenderLock: the rows point at the stored strings

  std::array<freeink::ui::ListItem, 2> items;
};
