#if CROSSPOINT_FLASHCARDS

#include "FlashcardStudyActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <string_view>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/DictHtmlPages.h"

using Button = MappedInputManager::Button;
using flashcards::CardAction;
using flashcards::Rating;

namespace {
constexpr unsigned long HOLD_MS = 700;
constexpr int HOLD_HINT_GAP = 6;

// The clock has whole seconds; add milliseconds so two answers never share a time.
// 0 while the time is not known.
int64_t nowMs() {
  const uint32_t now = FlashcardSession::now();
  return now == 0 ? 0 : static_cast<int64_t>(now) * 1000 + millis() % 1000;
}

void appendEscaped(std::string& out, const std::string_view text) {
  for (const char c : text) {
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '\n':
        out += "<br/>";
        break;
      default:
        out += c;
    }
  }
}

bool hasText(const std::string_view html) {
  bool inTag = false;
  for (const char c : html) {
    if (c == '<') inTag = true;
    if (!inTag && c != ' ') return true;
    if (c == '>') inTag = false;
  }
  return false;
}

// Days if positive, seconds if negative, as in the card file.
// The page where the text below the line starts; it can be the page after the line.
size_t answerPage(const std::vector<std::unique_ptr<Page>>& pages) {
  for (size_t i = 0; i < pages.size(); ++i) {
    const auto& elements = pages[i]->elements;
    const auto rule = std::find_if(elements.begin(), elements.end(),
                                   [](const auto& element) { return element->getTag() == TAG_PageHorizontalRule; });
    if (rule == elements.end()) continue;
    return rule + 1 == elements.end() && i + 1 < pages.size() ? i + 1 : i;
  }
  return 0;
}

int intervalsHeight(const GfxRenderer& renderer) { return renderer.getLineHeight(SMALL_FONT_ID) + HOLD_HINT_GAP; }

void formatInterval(const int32_t interval, char* out, const size_t size) {
  if (interval == 0) {
    out[0] = '\0';
  } else if (interval < 0) {
    const int minutes = std::max<int>(1, (-interval + 30) / 60);
    snprintf(out, size, minutes < 60 ? "%dm" : "%dh", minutes < 60 ? minutes : (minutes + 30) / 60);
  } else {
    snprintf(out, size, "%dd", static_cast<int>(interval));
  }
}
}  // namespace

void FlashcardStudyActivity::onEnter() {
  Activity::onEnter();
  {
    RenderLock lock;
    flashcards::CardText name;
    if (session.cards.readDeckName(deck, name)) deckName = name.view();
  }
  showNext();
}

void FlashcardStudyActivity::onExit() {
  Activity::onExit();
  if (auto* fonts = renderer.getFontCacheManager()) fonts->releaseSdFontCaches();
}

FlashcardStudyActivity::Body FlashcardStudyActivity::body() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  // The two lines above the button hints hold the intervals and what holding a button does;
  // keep them free on both sides so the question does not move when the answer appears.
  const int bottom = metrics.buttonHintsHeight + intervalsHeight(renderer) + renderer.getLineHeight(TINY_FONT_ID) +
                     2 * metrics.verticalSpacing;
  return {metrics.contentSidePadding, y, renderer.getScreenWidth() - 2 * metrics.contentSidePadding,
          renderer.getScreenHeight() - y - bottom};
}

void FlashcardStudyActivity::showProblem(const char* text) {
  problem = text;
  side = Side::Unreadable;
  seen = false;
  pages.clear();
  requestUpdate();
}

bool FlashcardStudyActivity::layOut(const std::string& html) {
  const Body area = body();
  page = 0;
  pages.clear();
  // A card that is only a picture or a sound has no text here, which is no error.
  return !hasText(html) || buildDictionaryHtmlPages(renderer, html, area.width, area.height, pages, false);
}

void FlashcardStudyActivity::updateCounts() {
  char counts[32];
  const auto left = session.queue.counts(deck, FlashcardSession::now());
  snprintf(counts, sizeof(counts), tr(STR_FLASHCARDS_COUNTS), static_cast<unsigned>(left.newCards),
           static_cast<unsigned>(left.learning), static_cast<unsigned>(left.reviews));
  status.clear();
  if (session.queue.isFlagged(card)) status += std::string(tr(STR_FLASHCARDS_FLAGGED)) + "  ";
  if (session.queue.isMarked(card)) status += std::string(tr(STR_FLASHCARDS_MARKED)) + "  ";
  status += counts;
}

void FlashcardStudyActivity::showNext() {
  const auto next = session.queue.next(deck, FlashcardSession::now());
  if (next.card != flashcards::NO_CARD) {
    showCard(next.card);
    return;
  }
  RenderLock lock;
  problem = nullptr;
  side = Side::Finished;
  seen = false;
  card = flashcards::NO_CARD;
  updateCounts();
  waitUntil = next.waitUntil;
  pages.clear();
  requestUpdate();
}

void FlashcardStudyActivity::showCard(const uint32_t index) {
  RenderLock lock;
  card = index;
  updateCounts();
  if (!session.cards.readCards(index, 1, &record)) return showProblem(tr(STR_FLASHCARDS_UNREADABLE));
  // The initials are only a help for a card seen for the first time today.
  hintHidden = !session.queue.isRepeat(index) && (record.flags & flashcards::CARD_HINT_ON_REQUEST) &&
               record.hintShown < record.hintLen;
  shownAt = millis();
  showQuestion();
}

bool FlashcardStudyActivity::questionHtml(const bool withHint, std::string& html) {
  flashcards::CardText text;
  if (!session.cards.readQuestion(record, text)) return false;
  html = "<p>";
  html += text.view();
  html += "</p>";
  if (!withHint || record.hintLen == 0) return true;
  if (!session.cards.readHint(record, text)) return false;
  const bool whole = !hintHidden && (session.queue.isRepeat(card) || (record.flags & flashcards::CARD_HINT_ON_REQUEST));
  const auto shown = text.view().substr(0, whole ? record.hintLen : record.hintShown);
  if (!shown.empty()) {
    // The same line as on the answer side, so the answer appears where the initials were.
    if (!(record.flags & flashcards::CARD_ANSWER_REPLACES_QUESTION)) html += "<hr/>";
    html += "<p>";
    appendEscaped(html, shown);
    html += "</p>";
  }
  return true;
}

void FlashcardStudyActivity::showQuestion() {
  std::string html;
  if (!questionHtml(true, html)) return showProblem(tr(STR_FLASHCARDS_UNREADABLE));
  if (!layOut(html)) return showProblem(tr(STR_FLASHCARDS_NOT_SHOWN));
  problem = nullptr;
  side = Side::Question;
  seen = false;
  requestUpdate();
}

void FlashcardStudyActivity::showWholeHint() {
  RenderLock lock;
  hintHidden = false;
  showQuestion();
  page = answerPage(pages);
}

void FlashcardStudyActivity::showAnswer() {
  RenderLock lock;
  std::string html;
  if (!(record.flags & flashcards::CARD_ANSWER_REPLACES_QUESTION)) {
    if (!questionHtml(false, html)) return showProblem(tr(STR_FLASHCARDS_UNREADABLE));
    html += "<hr/>";
  }
  flashcards::CardText text;
  if (!session.cards.readAnswer(record, text)) return showProblem(tr(STR_FLASHCARDS_UNREADABLE));
  html += "<p>";
  html += text.view();
  html += "</p>";
  if (!layOut(html)) return showProblem(tr(STR_FLASHCARDS_NOT_SHOWN));
  page = firstAnswerPage = answerPage(pages);
  problem = nullptr;
  side = Side::Answer;
  seen = false;
  requestUpdate();
}

void FlashcardStudyActivity::rate(const Rating rating) {
  const int64_t at = nowMs();
  goOn(at != 0 && session.queue.answer(card, rating, at, millis() - shownAt));
}

void FlashcardStudyActivity::goOn(const bool saved) {
  if (saved) return showNext();
  RenderLock lock;
  problem = tr(STR_FLASHCARDS_NOT_SAVED);
  seen = false;
  requestUpdate();
}

void FlashcardStudyActivity::openMenu() {
  const bool flagged = session.queue.isFlagged(card);
  const bool marked = session.queue.isMarked(card);
  const StrId labels[] = {
      flagged ? StrId::STR_FLASHCARDS_UNFLAG_CARD : StrId::STR_FLASHCARDS_FLAG_CARD,
      marked ? StrId::STR_FLASHCARDS_UNMARK_NOTE : StrId::STR_FLASHCARDS_MARK_NOTE,
      StrId::STR_FLASHCARDS_BURY_CARD,
      StrId::STR_FLASHCARDS_BURY_NOTE,
      StrId::STR_FLASHCARDS_SUSPEND_CARD,
      StrId::STR_FLASHCARDS_SUSPEND_NOTE,
  };
  const std::array<CardAction, std::size(labels)> actions = {
      flagged ? CardAction::UnflagCard : CardAction::FlagCard,
      marked ? CardAction::UnmarkNote : CardAction::MarkNote,
      CardAction::BuryCard,
      CardAction::BuryNote,
      CardAction::SuspendCard,
      CardAction::SuspendNote,
  };
  RenderLock lock;
  seen = false;
  menu.show(StrId::STR_FLASHCARDS_CARD_MENU, labels, static_cast<int>(std::size(labels)), 0,
            [this, actions](const int index) { act(actions[index]); });
  requestUpdate();
}

void FlashcardStudyActivity::act(const CardAction action) {
  const int64_t at = nowMs();
  const bool saved = at != 0 && session.queue.act(card, action, at);
  const bool staysHere = action >= CardAction::FlagCard;
  if (!saved || !staysHere) return goOn(saved);
  RenderLock lock;
  if (side != Side::Unreadable) problem = nullptr;
  updateCounts();
  requestUpdate();
}

void FlashcardStudyActivity::undo() {
  if (!session.queue.canUndo()) return;
  const uint32_t previous = session.queue.undo();
  if (previous == flashcards::NO_CARD) return goOn(false);
  showCard(previous);
}

// False if there is no page that way.
bool FlashcardStudyActivity::turnPage(const int step) {
  RenderLock lock;
  const int target = static_cast<int>(page) + step;
  if (target < 0 || target >= static_cast<int>(pages.size())) return false;
  page = target;
  problem = nullptr;
  seen = false;
  requestUpdate();
  return true;
}

void FlashcardStudyActivity::prepareForSleep() { APP_STATE.flashcardDeck = deck; }

void FlashcardStudyActivity::loop() {
  if (!menu.isActive() && mappedInput.wasLongPressed(Button::Back, HOLD_MS)) {
    finish();
    return;
  }
  if (!seen) {
    // A quick second press must not act on what is not on the screen yet, nor when it ends after that.
    for (const Button button : {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down}) {
      if (mappedInput.isPressed(button)) mappedInput.suppressNextRelease(button);
    }
    return;
  }
  if (menu.isActive()) {
    menu.handleInput(mappedInput, [this] { requestUpdate(); });
    if (menu.isActive()) return;
    RenderLock lock;  // a menu drawn just now would set it again
    seen = false;     // until the card is drawn again without the menu
    return;
  }
  // Also for a card that cannot be shown, so that it does not block its deck.
  if (side != Side::Finished && mappedInput.wasLongPressed(Button::Confirm, HOLD_MS)) return openMenu();
  // The side buttons, left and right. They turn the pages of a long text first.
  const bool sideLeft = mappedInput.wasReleased(Button::Up);
  const bool sideRight = mappedInput.wasReleased(Button::Down);
  // Not back to the question from the answer, where it looks like the next card.
  const bool mayGoBack = side != Side::Answer || page > firstAnswerPage;
  if ((sideRight && turnPage(1)) || (sideLeft && mayGoBack && turnPage(-1))) return;

  if (side == Side::Answer) {
    if (sideLeft) return rate(Rating::Again);
    if (sideRight) return rate(Rating::Good);
    // From Again to Easy by where the buttons are, also if they are remapped.
    const auto roles = mappedInput.frontRolesInPhysicalOrder();
    for (size_t i = 0; i < roles.size(); ++i) {
      if (mappedInput.wasReleased(roles[i])) return rate(static_cast<Rating>(i + 1));
    }
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(Button::Left) && session.queue.canUndo()) return undo();
  if (side == Side::Finished) {
    if (waitUntil != 0 && FlashcardSession::now() >= waitUntil) showNext();
    return;
  }
  if (side == Side::Unreadable) return;
  if (sideLeft || sideRight || mappedInput.wasReleased(Button::Confirm)) return showAnswer();
  if (mappedInput.wasReleased(Button::Right) && hintHidden) showWholeHint();
}

void FlashcardStudyActivity::drawAboveButtons(const std::array<const char*, 4>& texts, const int font, const int lift) {
  // Centers of the four button hints on a 480 px wide screen.
  static constexpr int CENTERS[] = {86, 182, 298, 394};
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing / 2 - lift -
                renderer.getLineHeight(font);
  for (size_t i = 0; i < texts.size(); ++i) {
    renderer.drawText(font, CENTERS[i] - renderer.getTextWidth(font, texts[i]) / 2, y, texts[i]);
  }
}

void FlashcardStudyActivity::drawHoldHints() {
  const bool rating = side == Side::Answer;
  const auto roles = mappedInput.frontRolesInPhysicalOrder();
  std::array<const char*, 4> texts{};
  for (size_t i = 0; i < texts.size(); ++i) {
    texts[i] = "";
    if (roles[i] == Button::Confirm) texts[i] = tr(STR_FLASHCARDS_HOLD_MENU);
    // Elsewhere a short press on Back leaves too.
    if (roles[i] == Button::Back && rating) texts[i] = tr(STR_FLASHCARDS_HOLD_EXIT);
  }
  drawAboveButtons(texts, TINY_FONT_ID, rating ? intervalsHeight(renderer) : 0);
}

void FlashcardStudyActivity::drawIntervals() {
  char intervals[flashcards::RATING_COUNT][16];
  const bool repeat = session.queue.isRepeat(card);
  const uint32_t now = FlashcardSession::now();
  for (size_t i = 0; i < flashcards::RATING_COUNT; ++i) {
    if (repeat) {
      formatInterval(session.queue.nextInterval(card, static_cast<Rating>(i + 1), now), intervals[i],
                     sizeof(intervals[i]));
    } else {
      snprintf(intervals[i], sizeof(intervals[i]), "%.*s", static_cast<int>(sizeof(record.labels[i])),
               record.labels[i]);
    }
  }
  drawAboveButtons({intervals[0], intervals[1], intervals[2], intervals[3]}, SMALL_FONT_ID, 0);
}

void FlashcardStudyActivity::finishedText(char* out, const size_t size) const {
  const uint32_t now = FlashcardSession::now();
  if (waitUntil > now) {
    snprintf(out, size, tr(STR_FLASHCARDS_NEXT_IN), static_cast<unsigned>((waitUntil - now + 59) / 60));
  } else {
    snprintf(out, size, "%s", tr(STR_FLASHCARDS_DONE));
  }
}

void FlashcardStudyActivity::render(RenderLock&&) {
  if (side == Side::Opening) return;
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 deckName.c_str(), status.c_str());

  const Body area = body();
  if (problem || side == Side::Finished) {
    char text[96];
    if (problem) {
      snprintf(text, sizeof(text), "%s", problem);
    } else {
      finishedText(text, sizeof(text));
    }
    renderer.drawCenteredText(UI_12_FONT_ID, area.y + area.height / 2, text);
  } else if (page < pages.size()) {
    const int font = SETTINGS.getReaderFontId();
    // The first pass only collects the glyphs, so they load from the card in one go.
    auto scope = renderer.getFontCacheManager()->createPrewarmScope();
    pages[page]->render(renderer, font, area.x, area.y);
    scope.endScanAndPrewarm();
    pages[page]->render(renderer, font, area.x, area.y);
  }

  if (menu.processRender(renderer, mappedInput)) {
    seen = true;
    return;
  }

  const char* undoLabel = session.queue.canUndo() ? tr(STR_FLASHCARDS_UNDO) : "";
  MappedInputManager::Labels labels;
  if (side == Side::Answer) {
    drawIntervals();
    labels = {tr(STR_FLASHCARDS_AGAIN), tr(STR_FLASHCARDS_HARD), tr(STR_FLASHCARDS_GOOD), tr(STR_FLASHCARDS_EASY)};
  } else if (side == Side::Question) {
    labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_FLASHCARDS_ANSWER), undoLabel,
                                   hintHidden ? tr(STR_FLASHCARDS_INITIALS) : "");
  } else {
    labels = mappedInput.mapLabels(tr(STR_BACK), "", undoLabel, "");
  }
  if (side != Side::Finished) drawHoldHints();
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
  seen = true;
}

#endif  // CROSSPOINT_FLASHCARDS
