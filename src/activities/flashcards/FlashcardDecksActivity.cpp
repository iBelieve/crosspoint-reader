#if CROSSPOINT_FLASHCARDS

#include "FlashcardDecksActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "FlashcardStudyActivity.h"
#include "FlashcardSyncActivity.h"
#include "FlashcardSyncSettingsActivity.h"
#include "FlashcardSyncStore.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr uint16_t LISTED_LEVELS = 2;
}

void FlashcardDecksActivity::onEnter() {
  UiListActivity::onEnter();
  openCards();
  const auto resumeRow =
      std::find_if(rows.begin(), rows.end(), [this](const Row& row) { return row.deck == resumeDeck; });
  if (resumeRow != rows.end()) {
    study(static_cast<int>(resumeRow - rows.begin()));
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
  items.reserve(deckCount + 1);
  for (uint16_t deck = 0; deck < deckCount; ++deck) {
    const uint16_t depth = session->cards.deckDepth(deck);
    if (depth >= LISTED_LEVELS) continue;
    Row row;
    row.deck = deck;
    if (depth > 0) row.name = "    ";  // indent subdecks below their parent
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
    item.actionValue = static_cast<int16_t>(items.size());
    items.push_back(item);
  }
  fui::ListItem syncRow;
  syncRow.label = tr(STR_FLASHCARDS_SYNC);
  syncRow.actionValue = static_cast<int16_t>(items.size());
  items.push_back(syncRow);
}

const char* FlashcardDecksActivity::headerTitle() const { return tr(STR_FLASHCARDS); }

void FlashcardDecksActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index < deckCount()) {
    study(index);
  } else if (FLASHCARD_SYNC_STORE.isSet()) {
    sync();
  } else {
    openSyncSettings();
  }
}

void FlashcardDecksActivity::study(const int row) {
  nav.selected = row;
  auto screen = makeUniqueNoThrow<FlashcardStudyActivity>(renderer, mappedInput, *session, rows[row].deck);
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
