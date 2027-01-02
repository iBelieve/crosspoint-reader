#if CROSSPOINT_BIBLE

#include "ContentSyncActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <SecureHttpClient.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include "ContentFiles.h"
#include "ContentSyncStore.h"
#include "MappedInputManager.h"
#include "Sha256.h"
#include "SilentRestart.h"
#include "activities/flashcards/IsrgRoots.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/WifiPowerSaveGuard.h"

using contentsync::Status;

namespace {
constexpr unsigned long BUTTON_READ_MS = 20;
constexpr unsigned long CHECK_SHOW_MS = 1500;
constexpr uint32_t TIMEOUT_MS = 15000;

// Fills in the numbers and the name of a translated message.
template <typename... Args>
std::string formatted(const char* format, Args... args) {
  char text[256];
  snprintf(text, sizeof(text), format, args...);
  return text;
}

std::string resultText(const contentsync::Result& result) {
  std::string text;
  const auto add = [&text](const std::string& line) {
    if (!text.empty()) text += '\n';
    text += line;
  };
  switch (result.status) {
    case Status::Ok:
      if (result.updated == 0 && result.unreadable == 0) add(tr(STR_CONTENT_UP_TO_DATE));
      break;
    case Status::NoReply:
      add(tr(STR_CONTENT_NO_REPLY));
      break;
    case Status::WrongToken:
      add(tr(STR_CONTENT_WRONG_TOKEN));
      break;
    case Status::ServiceError:
      add(tr(STR_CONTENT_SERVICE_ERROR));
      break;
    case Status::BadReply:
      add(tr(STR_CONTENT_BAD_REPLY));
      break;
    case Status::StorageError:
      add(tr(STR_FLASHCARDS_SD_ERROR));
      break;
  }
  if (result.updated > 0) add(formatted(tr(STR_CONTENT_UPDATED), result.updated));
  if (result.unreadable > 0) add(formatted(tr(STR_CONTENT_UNREADABLE), result.unreadable));
  return text;
}
}  // namespace

class ContentSyncActivity::ReaderHost final : public contentsync::Host {
 public:
  explicit ReaderHost(ContentSyncActivity& screen) : screen(screen) {
    http.setCACert(ISRG_ROOTS);
    http.setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
  }

  int fetchList(std::string& body) override {
    bool tooLong = false;
    const int status = get("/api/v1/files", [&](const uint8_t* data, const size_t length) {
      tooLong = body.size() + length > contentsync::MAX_LIST_BYTES;
      if (!tooLong) body.append(reinterpret_cast<const char*>(data), length);
      return !tooLong;
    });
    if (tooLong) LOG_ERR("CONTENT", "The list is too long");
    return status;
  }

  int fetchFile(const contentsync::Entry& entry, contentsync::Entry& got, bool& saved) override {
    HalFile file;
    saved = Storage.openFileForWrite("CONTENT", contentFiles::STAGED_PATH, file);
    if (!saved) return 0;
    Sha256 hash;
    const int status =
        get("/api/v1/files/" + contentsync::toHex(entry.digest), [&](const uint8_t* data, const size_t length) {
          if (http.getStatus() != 200) return true;
          if (length > entry.size - got.size) return false;
          saved = file.write(data, length) == length;
          got.size += static_cast<uint32_t>(length);
          hash.add(data, length);
          return saved;
        });
    got.digest = hash.finish();
    if (!file.close()) saved = false;
    return status;
  }

  bool describe(const std::string& path, const uint32_t size, contentsync::Digest& digest) override {
    return contentFiles::describe(path, size, digest, [this] { return screen.isCancelled(); });
  }
  bool isReadable(const std::string& path) override { return contentFiles::isReadable(path); }
  bool install(const std::string& path) override { return contentFiles::install(path); }
  void dropStaged() override {
    if (Storage.exists(contentFiles::STAGED_PATH)) Storage.remove(contentFiles::STAGED_PATH);
  }

  void show(const contentsync::Step step, const std::string* path, const int number, const int total) override {
    if (screen.isCancelled()) return;
    const char* name = path ? path->c_str() + path->rfind('/') + 1 : "";
    switch (step) {
      case contentsync::Step::List:
        screen.show(tr(STR_CONTENT_LISTING));
        break;
      case contentsync::Step::Check:
        // A small file is checked faster than the screen can draw its name.
        if (number > 1 && millis() - checkShownAt < CHECK_SHOW_MS) break;
        checkShownAt = millis();
        screen.show(formatted(tr(STR_CONTENT_CHECKING), number, total, name));
        break;
      case contentsync::Step::Download:
        screen.show(formatted(tr(STR_CONTENT_DOWNLOADING), number, total, name));
        break;
    }
  }

 private:
  int get(const std::string& call, const freeink::SecureHttpClient::DataCallback& take) {
    const auto stop = [this] { return screen.isCancelled(); };
    if (stop() || !http.begin(CONTENT_SYNC_STORE.getUrl() + call)) return 0;
    http.setTimeout(TIMEOUT_MS);
    http.addHeader("Authorization", "Bearer " + CONTENT_SYNC_STORE.getToken());
    const int status = http.GET(take, stop);
    return status > 0 && http.responseComplete() ? status : 0;
  }

  ContentSyncActivity& screen;
  unsigned long checkShownAt = 0;
  freeink::SecureHttpClient http;
};

void ContentSyncActivity::onEnter() {
  Activity::onEnter();
  if (WiFi.status() == WL_CONNECTED) {
    requestUpdate();
    return;
  }
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("CONTENT", "OOM: WiFi screen");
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

void ContentSyncActivity::onExit() {
  Activity::onExit();
  if (WiFi.getMode() == WIFI_MODE_NULL) return;
  WiFi.disconnect(false);
  delay(30);
  silentRestart();
}

// The sync blocks, so the button has to be read from inside it.
bool ContentSyncActivity::isCancelled() {
  if (cancelled || millis() - buttonReadAt < BUTTON_READ_MS) return cancelled;
  buttonReadAt = millis();
  mappedInput.update(true);
  // A power click that acts as Back is only reported as an edge, for one update.
  cancelled = mappedInput.isPressed(MappedInputManager::Button::Back) ||
              mappedInput.wasPressed(MappedInputManager::Button::Back);
  return cancelled;
}

void ContentSyncActivity::show(std::string text) {
  {
    RenderLock lock;
    message = std::move(text);
  }
  requestUpdateAndWait();
}

void ContentSyncActivity::loop() {
  if (!finished) {
    contentsync::Result result;
    {
      WifiPowerSaveGuard fullSpeed;
      show(tr(STR_CONTENT_LISTING));
      // Certificates are checked against this clock, and new files are dated by it.
      if (!halClock.syncFromNTP()) LOG_ERR("CONTENT", "Clock not set from the network");
      const auto host = makeUniqueNoThrow<ReaderHost>(*this);
      if (!host) {
        LOG_ERR("CONTENT", "OOM: sync");
        finish();
        return;
      }
      result = contentsync::sync(*host);
    }
    LOG_INF("CONTENT", "Sync: status %d, %d updated, %d unreadable", static_cast<int>(result.status), result.updated,
            result.unreadable);
    finished = true;
    // After a cancel, letting go of Back leaves. A power click has no release to wait for.
    if (cancelled && !mappedInput.isPressed(MappedInputManager::Button::Back)) {
      finish();
      return;
    }
    show(resultText(result));
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void ContentSyncActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_CONTENT_SYNC));
  int y = renderer.getScreenHeight() / 2 - renderer.getLineHeight(UI_12_FONT_ID);
  for (size_t start = 0; start < message.size();) {
    const size_t end = std::min(message.find('\n', start), message.size());
    const auto lines = renderer.wrappedText(UI_12_FONT_ID, message.substr(start, end - start).c_str(),
                                            renderer.getScreenWidth() - 2 * metrics.contentSidePadding, 3);
    for (const auto& line : lines) {
      renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
      y += renderer.getLineHeight(UI_12_FONT_ID);
    }
    start = end + 1;
  }
  const auto labels = mappedInput.mapLabels(finished ? tr(STR_BACK) : tr(STR_CANCEL), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSPOINT_BIBLE
