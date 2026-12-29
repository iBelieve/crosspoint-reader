#if CROSSPOINT_FLASHCARDS

#include "FlashcardSyncSettingsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "FlashcardSyncStore.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int ROW_URL = 0;
constexpr int ROW_ON_SLEEP = 2;
constexpr size_t MAX_LENGTH = 128;
}  // namespace

void FlashcardSyncSettingsActivity::onEnter() {
  UiListActivity::onEnter();
  {
    RenderLock lock;
    updateRows();
  }
  requestUpdate();
}

const char* FlashcardSyncSettingsActivity::headerTitle() const { return tr(STR_FLASHCARDS); }

void FlashcardSyncSettingsActivity::updateRows() {
  const auto& url = FLASHCARD_SYNC_STORE.getUrl();
  items[0].label = tr(STR_FLASHCARDS_SERVICE_ADDRESS);
  items[0].subtitle = url.empty() ? tr(STR_NOT_SET) : url.c_str();
  items[1].label = tr(STR_FLASHCARDS_TOKEN);
  items[1].subtitle = FLASHCARD_SYNC_STORE.getToken().empty() ? tr(STR_NOT_SET) : "******";
  items[ROW_ON_SLEEP].label = tr(STR_SYNC_ON_SLEEP);
  GUI.setCheckboxRow(items[ROW_ON_SLEEP], FLASHCARD_SYNC_STORE.getSyncOnSleep());
  for (size_t i = 0; i < items.size(); ++i) items[i].actionValue = static_cast<int16_t>(i);
}

void FlashcardSyncSettingsActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index == ROW_ON_SLEEP) {
    {
      RenderLock lock;
      FLASHCARD_SYNC_STORE.setSyncOnSleep(!FLASHCARD_SYNC_STORE.getSyncOnSleep());
      updateRows();
    }
    if (!FLASHCARD_SYNC_STORE.saveToFile()) LOG_ERR("CARDS", "Sync settings not saved");
    requestUpdate();
    return;
  }
  const bool isUrl = index == ROW_URL;
  std::string current = isUrl ? FLASHCARD_SYNC_STORE.getUrl() : FLASHCARD_SYNC_STORE.getToken();
  if (isUrl && current.empty()) current = "https://";
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
      renderer, mappedInput, isUrl ? tr(STR_FLASHCARDS_SERVICE_ADDRESS) : tr(STR_FLASHCARDS_TOKEN), current, MAX_LENGTH,
      isUrl ? InputType::Url : InputType::Password);
  if (!keyboard) {
    LOG_ERR("CARDS", "OOM: keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this, isUrl](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto& text = std::get<KeyboardResult>(result.data).text;
    {
      RenderLock lock;  // the rows show the stored strings
      refused = nullptr;
      if (isUrl) {
        if (!FLASHCARD_SYNC_STORE.setUrl(text)) refused = tr(STR_FLASHCARDS_BAD_ADDRESS);
      } else {
        if (!FLASHCARD_SYNC_STORE.setToken(text)) refused = tr(STR_FLASHCARDS_BAD_TOKEN);
      }
      updateRows();
    }
    if (!FLASHCARD_SYNC_STORE.saveToFile()) LOG_ERR("CARDS", "Sync settings not saved");
  });
}

void FlashcardSyncSettingsActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  const int helpHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const fui::Rect help = screen.takeBottom(static_cast<int16_t>(helpHeight), 10);
  GUI.drawHelpText(renderer, Rect{help.x, help.y, help.width, helpHeight},
                   refused ? refused : tr(STR_FLASHCARDS_WEB_HINT));
  fui::ListProps props = makeListProps();
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

#endif  // CROSSPOINT_FLASHCARDS
