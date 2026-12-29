#pragma once

#include <memory>
#include <string>
#include <vector>

#include "FlashcardSession.h"
#include "activities/UiListActivity.h"

// The decks on the card file, each with what is left to study today.
class FlashcardDecksActivity final : public UiListActivity {
 public:
  FlashcardDecksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Flashcards", renderer, mappedInput) {}

  void onEnter() override;

 private:
  struct Row {
    std::string name;
    std::string counts;
  };

  int listCount() const override { return static_cast<int>(items.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { onGoHome(); }
  const char* headerTitle() const override;

  void loadRows();

  std::unique_ptr<FlashcardSession> session;
  const char* problem = nullptr;  // shown instead of the decks
  std::vector<Row> rows;
  std::vector<freeink::ui::ListItem> items;
};
