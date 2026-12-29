#if CROSSPOINT_FLASHCARDS

#include "FlashcardDecksActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "FlashcardStudyActivity.h"
#include "FlashcardSyncActivity.h"
#include "FlashcardSyncSettingsActivity.h"
#include "FlashcardSyncStore.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

void FlashcardDecksActivity::onEnter() {
  UiListActivity::onEnter();
  openCards();
  if (resumeDeck < deckCount()) {
    study(resumeDeck);
  } else {
    requestUpdate();
  }
}

void FlashcardDecksActivity::openCards() {
  problem = nullptr;
  session = makeUniqueNoThrow<FlashcardSession>();
  if (!session) {
    LOG_ERR("CARDS", "OOM: session");
    problem = tr(STR_MEMORY_ERROR);
  } else if (FlashcardSession::now() == 0) {
    problem = tr(STR_FLASHCARDS_SET_CLOCK);
  } else {
    const auto status = session->open();
    if (status == flashcards::CardFileStatus::Missing) {
      problem = tr(STR_FLASHCARDS_NONE);
    } else if (status != flashcards::CardFileStatus::Ok) {
      problem = tr(STR_FLASHCARDS_UNREADABLE);
    }
  }
  loadRows();
}

void FlashcardDecksActivity::loadRows() {
  RenderLock lock;
  const uint32_t now = FlashcardSession::now();
  const uint16_t deckCount = problem ? 0 : session->cards.deckCount();
  rows.clear();
  items.clear();
  rows.reserve(deckCount);
  items.reserve(deckCount + 2);
  for (uint16_t deck = 0; deck < deckCount; ++deck) {
    Row row;
    // Indent subdecks below their parent.
    for (uint16_t parent = session->cards.deck(deck).parent; parent != flashcards::NO_DECK;
         parent = session->cards.deck(parent).parent) {
      row.name += "    ";
    }
    flashcards::CardText name;
    if (session->cards.readDeckName(deck, name)) row.name += name.view();
    const auto counts = session->queue.counts(deck, now);
    char text[64];
    snprintf(text, sizeof(text), tr(STR_FLASHCARDS_COUNTS), static_cast<unsigned>(counts.newCards),
             static_cast<unsigned>(counts.learning), static_cast<unsigned>(counts.reviews));
    row.counts = text;
    rows.push_back(std::move(row));

    fui::ListItem item;
    item.label = rows.back().name.c_str();
    item.value = rows.back().counts.c_str();
    item.actionValue = static_cast<int16_t>(deck);
    items.push_back(item);
  }
  for (const char* label : {tr(STR_FLASHCARDS_SYNC), tr(STR_FLASHCARDS_SYNC_SETTINGS)}) {
    fui::ListItem item;
    item.label = label;
    item.actionValue = static_cast<int16_t>(items.size());
    items.push_back(item);
  }
}

const char* FlashcardDecksActivity::headerTitle() const { return tr(STR_FLASHCARDS); }

void FlashcardDecksActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index < deckCount()) {
    study(static_cast<uint16_t>(index));
  } else if (index == deckCount() && FLASHCARD_SYNC_STORE.isSet()) {
    sync();
  } else {
    openSyncSettings();
  }
}

void FlashcardDecksActivity::study(const uint16_t deck) {
  nav.selected = deck;
  auto screen = makeUniqueNoThrow<FlashcardStudyActivity>(renderer, mappedInput, *session, deck);
  if (!screen) {
    LOG_ERR("CARDS", "OOM: study screen");
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { loadRows(); });
}

void FlashcardDecksActivity::sync() {
  auto screen = makeUniqueNoThrow<FlashcardSyncActivity>(renderer, mappedInput);
  if (!screen) {
    LOG_ERR("CARDS", "OOM: sync screen");
    return;
  }
  session.reset();  // the card file must be closed to be replaced
  // Only returns here if no WiFi was used; otherwise the reader restarts.
  startActivityForResult(std::move(screen), [this](const ActivityResult&) { openCards(); });
}

void FlashcardDecksActivity::openSyncSettings() {
  auto screen = makeUniqueNoThrow<FlashcardSyncSettingsActivity>(renderer, mappedInput);
  if (!screen) {
    LOG_ERR("CARDS", "OOM: sync settings");
    return;
  }
  startActivityForResult(std::move(screen), [](const ActivityResult&) {});
}

void FlashcardDecksActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  const int captionHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const fui::Rect caption = screen.takeTop(static_cast<int16_t>(captionHeight), 10);
  GUI.drawHelpText(renderer, Rect{caption.x, caption.y, caption.width, captionHeight},
                   problem ? problem : tr(STR_FLASHCARDS_COUNTS_KEY));
  fui::ListProps props = makeListProps();
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

#endif  // CROSSPOINT_FLASHCARDS
