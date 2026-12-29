#if CROSSPOINT_FLASHCARDS

#include "FlashcardSyncActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <SecureHttpClient.h>
#include <WiFi.h>

#include <functional>
#include <utility>

#include "FlashcardSession.h"
#include "FlashcardSyncStore.h"
#include "IsrgRoots.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/WifiPowerSaveGuard.h"

using flashcards::SyncStatus;

namespace {
constexpr unsigned long BUTTON_READ_MS = 20;
constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
// The service syncs with Anki and replays the answers before it replies.
constexpr uint32_t REPLY_TIMEOUT_MS = 120000;

class HttpCardService final : public flashcards::CardService {
 public:
  explicit HttpCardService(std::function<bool()> cancelled) : cancelled(std::move(cancelled)) {
    http.setCACert(ISRG_ROOTS);
    http.setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
  }

  int sendAnswers(const uint8_t* log, const size_t bytes) override {
    if (!begin("/api/v1/answers")) return 0;
    http.addHeader("Content-Type", "application/octet-stream");
    return complete(http.sendRequest("POST", log, bytes, [](const uint8_t*, size_t) { return true; }, cancelled));
  }

  int fetchCards(const char* path, bool& saved) override {
    HalFile file;
    saved = Storage.ensureDirectoryExists("/flashcards") && Storage.openFileForWrite("CARDS", path, file);
    if (!saved) return 0;
    int status = 0;
    if (begin("/api/v1/cards")) {
      status = complete(http.GET(
          [&](const uint8_t* data, const size_t len) {
            // The body of an error reply is not a card file.
            if (http.getStatus() == 200) saved = file.write(data, len) == len;
            return saved;
          },
          cancelled));
    }
    if (!file.close()) saved = false;
    return status;
  }

 private:
  bool begin(const char* call) {
    if (!http.begin(FLASHCARD_SYNC_STORE.getUrl() + call)) return false;
    http.setTimeout(CONNECT_TIMEOUT_MS);
    if (!http.connect(cancelled)) return false;
    http.setTimeout(REPLY_TIMEOUT_MS);
    http.addHeader("Authorization", "Bearer " + FLASHCARD_SYNC_STORE.getToken());
    return true;
  }
  int complete(const int status) { return status > 0 && http.responseComplete() ? status : 0; }

  std::function<bool()> cancelled;
  freeink::SecureHttpClient http;
};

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
      return StrId::STR_FLASHCARDS_NOT_SAVED;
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

void FlashcardSyncActivity::sync() {
  WifiPowerSaveGuard fullSpeed;
  // Answers carry the time from this clock, and certificates are checked against it.
  if (!halClock.syncFromNTP()) LOG_ERR("CARDS", "Clock not set from the network");
  // The calls block, so the button has to be read from inside them.
  bool cancelled = false;
  unsigned long readAt = millis();
  HttpCardService service([this, &cancelled, &readAt] {
    if (cancelled || millis() - readAt < BUTTON_READ_MS) return cancelled;
    readAt = millis();
    mappedInput.update();
    cancelled = mappedInput.isPressed(MappedInputManager::Button::Back);
    return cancelled;
  });
  status = flashcards::syncCards(service, FlashcardSession::PATHS);
}

void FlashcardSyncActivity::loop() {
  if (!finished) {
    requestUpdateAndWait();  // shows "Syncing" before the calls block
    sync();
    finished = true;
    requestUpdate();  // after a cancel, letting go of Back leaves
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
