#if CROSSPOINT_FLASHCARDS

#include "FlashcardSyncActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <utility>

#include "FlashcardSync.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

using flashcards::SyncStatus;

namespace {
constexpr unsigned long BUTTON_READ_MS = 20;

StrId messageFor(const SyncStatus status) {
  switch (status) {
    case SyncStatus::Ok:
      return StrId::STR_FLASHCARDS_SYNCED;
    case SyncStatus::NoReply:
      return StrId::STR_FLASHCARDS_NO_REPLY;
    case SyncStatus::WrongToken:
      return StrId::STR_FLASHCARDS_WRONG_TOKEN;
    case SyncStatus::ServiceError:
      return StrId::STR_FLASHCARDS_SERVICE_ERROR;
    case SyncStatus::BadCards:
      return StrId::STR_FLASHCARDS_BAD_CARDS;
    case SyncStatus::StorageError:
      return StrId::STR_FLASHCARDS_SD_ERROR;
    case SyncStatus::OutOfMemory:
      return StrId::STR_MEMORY_ERROR;
  }
  return StrId::STR_FLASHCARDS_SERVICE_ERROR;
}
}  // namespace

void FlashcardSyncActivity::onEnter() {
  Activity::onEnter();
  if (WiFi.status() == WL_CONNECTED) {
    requestUpdate();
    return;
  }
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("CARDS", "OOM: WiFi screen");
    finish();
    return;
  }
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      finish();
    } else {
      requestUpdate();
    }
  });
}

void FlashcardSyncActivity::onExit() {
  Activity::onExit();
  if (WiFi.getMode() == WIFI_MODE_NULL) return;
  WiFi.disconnect(false);
  delay(30);
  silentRestartToFlashcards();
}

bool FlashcardSyncActivity::sync() {
  // The calls block, so the button has to be read from inside them.
  bool cancelled = false;
  unsigned long readAt = millis();
  status = flashcardSync::run([this, &cancelled, &readAt] {
    if (cancelled || millis() - readAt < BUTTON_READ_MS) return cancelled;
    readAt = millis();
    mappedInput.update(true);
    // A power click that acts as Back is only reported as an edge, for one update.
    cancelled = mappedInput.isPressed(MappedInputManager::Button::Back) ||
                mappedInput.wasPressed(MappedInputManager::Button::Back);
    return cancelled;
  });
  return cancelled;
}

void FlashcardSyncActivity::loop() {
  if (!finished) {
    requestUpdateAndWait();  // shows "Syncing" before the calls block
    const bool cancelled = sync();
    finished = true;
    // After a cancel, letting go of Back leaves. A power click has no release to wait for.
    if (cancelled && !mappedInput.isPressed(MappedInputManager::Button::Back)) {
      finish();
      return;
    }
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void FlashcardSyncActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_FLASHCARDS_SYNC));
  const char* text = finished ? I18N.get(messageFor(status)) : tr(STR_FLASHCARDS_SYNCING);
  const auto lines =
      renderer.wrappedText(UI_12_FONT_ID, text, renderer.getScreenWidth() - 2 * metrics.contentSidePadding, 3);
  int y = renderer.getScreenHeight() / 2 - renderer.getLineHeight(UI_12_FONT_ID);
  for (const auto& line : lines) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
    y += renderer.getLineHeight(UI_12_FONT_ID);
  }
  const auto labels = mappedInput.mapLabels(finished ? tr(STR_BACK) : tr(STR_CANCEL), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSPOINT_FLASHCARDS
