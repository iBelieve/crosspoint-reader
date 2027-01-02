#pragma once

#include <Epub/Page.h>

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "FlashcardSession.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "util/EarlyPowerClick.h"

// Shows one card after another from a deck and saves an answer for each.
class FlashcardStudyActivity final : public Activity {
 public:
  // `session` must outlive this screen.
  FlashcardStudyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, FlashcardSession& session,
                         const uint16_t deck)
      : Activity("FlashcardStudy", renderer, mappedInput), session(session), deck(deck) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void prepareForSleep() override;

 private:
  // Unreadable: `problem` says why, and the card can be neither answered nor rated.
  // Opening: no card chosen yet, nothing is drawn.
  enum class Side : uint8_t { Opening, Question, Answer, Unreadable, Finished };
  struct Body {
    int x, y, width, height;
  };

  void showNext();
  void showCard(uint32_t card);
  void showAnswer();
  void showWholeHint();
  void rate(flashcards::Rating rating);
  void openMenu();
  void act(flashcards::CardAction action);
  // Shows the next card, or says that the last action was not saved.
  void goOn(bool saved);
  void undo();
  bool turnPage(int step);
  void showProblem(const char* text);
  bool layOut(const std::string& html);
  bool questionHtml(bool withHint, std::string& html);
  void showQuestion();
  void updateCounts();
  void drawIntervals();
  void drawHoldHints();
  // One text above each front button, from left to right, `lift` px higher than just above it.
  void drawAboveButtons(const std::array<const char*, 4>& texts, int font, int lift);
  void finishedText(char* out, size_t size) const;
  Body body() const;

  FlashcardSession& session;
  const uint16_t deck;
  std::string deckName;
  std::string status;  // what is left in the deck, after the card's flag and mark
  Side side = Side::Opening;
  uint32_t card = flashcards::NO_CARD;
  flashcards::CardRecord record{};
  bool hintHidden = false;  // the rest of the hint can still be asked for
  std::vector<std::unique_ptr<Page>> pages;
  size_t page = 0;
  const char* problem = nullptr;  // shown instead of the card until the next step
  std::atomic<bool> seen{false};  // set by the render task once this side or page is on the screen
  EarlyPowerClick earlyPower;
  OptionPopup menu;
  uint32_t waitUntil = 0;
  unsigned long shownAt = 0;
};
