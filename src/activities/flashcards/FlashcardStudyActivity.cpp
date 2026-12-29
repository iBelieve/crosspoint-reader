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

// The clock has whole seconds; add milliseconds so two answers never share a time.
int64_t nowMs() { return static_cast<int64_t>(FlashcardSession::now()) * 1000 + millis() % 1000; }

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

// Days if positive, seconds if negative, as in the card file.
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
  flashcards::CardText name;
  if (session.cards.readDeckName(deck, name)) deckName = name.view();
  showNext();
}

void FlashcardStudyActivity::onExit() {
  Activity::onExit();
  if (auto* fonts = renderer.getFontCacheManager()) fonts->releaseSdFontCaches();
}

FlashcardStudyActivity::Body FlashcardStudyActivity::body() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  // The line above the button hints holds the intervals; keep it free on both
  // sides so the question does not move when the answer appears.
  const int bottom = metrics.buttonHintsHeight + renderer.getLineHeight(SMALL_FONT_ID) + 2 * metrics.verticalSpacing;
  return {metrics.contentSidePadding, y, renderer.getScreenWidth() - 2 * metrics.contentSidePadding,
          renderer.getScreenHeight() - y - bottom};
}

bool FlashcardStudyActivity::layOut(const std::string& html) {
  const Body area = body();
  page = 0;
  if (buildDictionaryHtmlPages(renderer, html, area.width, area.height, pages, false)) return true;
  problem = tr(STR_DICT_LOW_MEMORY);
  return false;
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
  side = Side::Finished;
  card = flashcards::NO_CARD;
  updateCounts();
  waitUntil = next.waitUntil;
  pages.clear();
  requestUpdate();
}

void FlashcardStudyActivity::showCard(const uint32_t index) {
  RenderLock lock;
  problem = nullptr;
  card = index;
  updateCounts();
  side = Side::Question;
  pages.clear();
  if (!session.cards.readCards(index, 1, &record)) {
    problem = tr(STR_FLASHCARDS_UNREADABLE);
  } else {
    // The initials are only a help for a card seen for the first time today.
    hintHidden = !session.queue.isRepeat(index) && (record.flags & flashcards::CARD_HINT_ON_REQUEST) &&
                 record.hintShown < record.hintLen;
    layOut(questionHtml(true));
  }
  questionPages = pages.size();
  shownAt = millis();
  requestUpdate();
}

std::string FlashcardStudyActivity::questionHtml(const bool withHint) {
  std::string html = "<p>";
  flashcards::CardText text;
  if (session.cards.readQuestion(record, text)) html += text.view();
  html += "</p>";
  if (withHint && record.hintLen > 0 && session.cards.readHint(record, text)) {
    const bool whole =
        !hintHidden && (session.queue.isRepeat(card) || (record.flags & flashcards::CARD_HINT_ON_REQUEST));
    const auto shown = text.view().substr(0, whole ? record.hintLen : record.hintShown);
    if (!shown.empty()) {
      html += "<p>";
      appendEscaped(html, shown);
      html += "</p>";
    }
  }
  return html;
}

void FlashcardStudyActivity::showWholeHint() {
  RenderLock lock;
  hintHidden = false;
  layOut(questionHtml(true));
  questionPages = pages.size();
  requestUpdate();
}

void FlashcardStudyActivity::showAnswer() {
  RenderLock lock;
  const bool replaces = record.flags & flashcards::CARD_ANSWER_REPLACES_QUESTION;
  std::string html = replaces ? std::string() : questionHtml(false) + "<hr/>";
  flashcards::CardText text;
  if (!session.cards.readAnswer(record, text)) {
    problem = tr(STR_FLASHCARDS_UNREADABLE);
  } else {
    html += "<p>";
    html += text.view();
    html += "</p>";
    layOut(html);
    // A question longer than a page: open where the answer starts.
    if (!replaces && questionPages > 1 && !pages.empty()) page = std::min(questionPages, pages.size()) - 1;
  }
  side = Side::Answer;
  requestUpdate();
}

void FlashcardStudyActivity::rate(const Rating rating) {
  goOn(session.queue.answer(card, rating, nowMs(), millis() - shownAt));
}

void FlashcardStudyActivity::goOn(const bool saved) {
  if (saved) return showNext();
  RenderLock lock;
  problem = tr(STR_FLASHCARDS_NOT_SAVED);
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
  menu.show(StrId::STR_FLASHCARDS_CARD_MENU, labels, static_cast<int>(std::size(labels)), 0,
            [this, actions](const int index) { act(actions[index]); });
  requestUpdate();
}

void FlashcardStudyActivity::act(const CardAction action) {
  const bool saved = session.queue.act(card, action, nowMs());
  const bool staysHere = action >= CardAction::FlagCard;
  if (!saved || !staysHere) return goOn(saved);
  RenderLock lock;
  updateCounts();
  requestUpdate();
}

void FlashcardStudyActivity::undo() {
  const uint32_t previous = session.queue.undo();
  if (previous != flashcards::NO_CARD) showCard(previous);
}

// False if there is no page that way.
bool FlashcardStudyActivity::turnPage(const int step) {
  RenderLock lock;
  const int target = static_cast<int>(page) + step;
  if (target < 0 || target >= static_cast<int>(pages.size())) return false;
  page = target;
  requestUpdate();
  return true;
}

void FlashcardStudyActivity::prepareForSleep() { APP_STATE.flashcardDeck = deck; }

void FlashcardStudyActivity::loop() {
  if (menu.isActive()) {
    menu.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  if (mappedInput.wasLongPressed(Button::Back, HOLD_MS)) {
    finish();
    return;
  }
  if (side != Side::Finished && mappedInput.wasLongPressed(Button::Confirm, HOLD_MS)) return openMenu();
  // The side buttons, left and right. Right shows the rest of a long text first.
  const bool sideLeft = mappedInput.wasReleased(Button::Up);
  const bool sideRight = mappedInput.wasReleased(Button::Down);
  if (sideRight && turnPage(1)) return;

  if (side == Side::Answer) {
    if (sideLeft || mappedInput.wasReleased(Button::Back)) return rate(Rating::Again);
    if (mappedInput.wasReleased(Button::Confirm)) return rate(Rating::Hard);
    if (sideRight || mappedInput.wasReleased(Button::Left)) return rate(Rating::Good);
    if (mappedInput.wasReleased(Button::Right)) return rate(Rating::Easy);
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
  if (sideLeft) turnPage(-1);
  if (sideRight || mappedInput.wasReleased(Button::Confirm)) return showAnswer();
  if (mappedInput.wasReleased(Button::Right) && hintHidden) showWholeHint();
}

void FlashcardStudyActivity::drawRatings() {
  // Centers of the four button hints on a 480 px wide screen.
  static constexpr int CENTERS[] = {86, 182, 298, 394};
  char intervals[flashcards::RATING_COUNT][16];
  const bool repeat = session.queue.isRepeat(card);
  for (size_t i = 0; i < flashcards::RATING_COUNT; ++i) {
    if (repeat) {
      formatInterval(session.queue.nextInterval(card, static_cast<Rating>(i + 1)), intervals[i], sizeof(intervals[i]));
    } else {
      snprintf(intervals[i], sizeof(intervals[i]), "%.*s", static_cast<int>(sizeof(record.labels[i])),
               record.labels[i]);
    }
  }
  // Through mapLabels, so each interval stays above its button if they are remapped.
  const auto shown = mappedInput.mapLabels(intervals[0], intervals[1], intervals[2], intervals[3]);
  const char* texts[] = {shown.btn1, shown.btn2, shown.btn3, shown.btn4};
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - renderer.getLineHeight(SMALL_FONT_ID) -
                metrics.verticalSpacing / 2;
  for (size_t i = 0; i < flashcards::RATING_COUNT; ++i) {
    renderer.drawText(SMALL_FONT_ID, CENTERS[i] - renderer.getTextWidth(SMALL_FONT_ID, texts[i]) / 2, y, texts[i]);
  }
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

  if (menu.processRender(renderer, mappedInput)) return;

  const char* undoLabel = session.queue.canUndo() ? tr(STR_FLASHCARDS_UNDO) : "";
  MappedInputManager::Labels labels;
  if (side == Side::Answer) {
    drawRatings();
    labels = mappedInput.mapLabels(tr(STR_FLASHCARDS_AGAIN), tr(STR_FLASHCARDS_HARD), tr(STR_FLASHCARDS_GOOD),
                                   tr(STR_FLASHCARDS_EASY));
  } else if (side == Side::Question) {
    labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_FLASHCARDS_ANSWER), undoLabel,
                                   hintHidden ? tr(STR_FLASHCARDS_INITIALS) : "");
  } else {
    labels = mappedInput.mapLabels(tr(STR_BACK), "", undoLabel, "");
  }
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
