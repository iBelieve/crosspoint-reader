#pragma once

#include <memory>
#include <string>
#include <vector>

#include "FlashcardSession.h"
#include "activities/UiListActivity.h"

// The decks on the card file, each with what is left to study today, and the
// way to sync them.
class FlashcardDecksActivity final : public UiListActivity {
 public:
  // Opens `resumeDeck` at once if there is such a deck.
  FlashcardDecksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                         const uint16_t resumeDeck = flashcards::NO_DECK)
      : UiListActivity("Flashcards", renderer, mappedInput), resumeDeck(resumeDeck) {}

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

  int deckCount() const { return static_cast<int>(rows.size()); }
  void openCards();
  void loadRows();
  void study(uint16_t deck);
  void sync();
  void openSyncSettings();

  const uint16_t resumeDeck;

  std::unique_ptr<FlashcardSession> session;
  const char* problem = nullptr;  // why there are no decks to show
  std::vector<Row> rows;
  std::vector<freeink::ui::ListItem> items;  // the decks, then the two sync rows
};
