#if CROSSPOINT_FLASHCARDS

#include "FlashcardSync.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <ServiceRoots.h>

#include <string>
#include <utility>

#include "CrossPointState.h"
#include "FlashcardSession.h"
#include "FlashcardSyncStore.h"
#include "network/WifiPowerSaveGuard.h"

namespace {
constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
// The service syncs with Anki and replays the answers before it replies.
constexpr uint32_t REPLY_TIMEOUT_MS = 120000;

class HttpCardService final : public flashcards::CardService {
 public:
  explicit HttpCardService(std::function<bool()> cancelled) : cancelled(std::move(cancelled)) {
    http.setCACert(SERVICE_ROOTS);
    http.setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
  }

  bool connect() override { return begin("/api/v1/answers"); }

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

// The reader cannot wake while it syncs, so a slow service must not hold it for long.
constexpr unsigned long SLEEP_SYNC_LIMIT_MS = 45000;

// Full name of the deck to wake into, or "" if there is none.
std::string deckToResume() {
  flashcards::CardFile cards;
  flashcards::CardText name;
  const int32_t deck = APP_STATE.flashcardDeck;
  if (deck < 0 || cards.open(FlashcardSession::PATHS.cards) != flashcards::CardFileStatus::Ok) return {};
  std::string path;
  for (uint16_t i = deck < cards.deckCount() ? deck : flashcards::NO_DECK; i != flashcards::NO_DECK;
       i = cards.deck(i).parent) {
    if (!cards.readDeckName(i, name)) {
      path.clear();
      break;
    }
    path.insert(0, "::").insert(2, name.view());
  }
  cards.close();
  return path;
}
}  // namespace

flashcards::SyncStatus flashcardSync::run(std::function<bool()> cancelled) {
  WifiPowerSaveGuard fullSpeed;
  // Answers carry the time from this clock, and certificates are checked against it.
  if (!halClock.syncFromNTP()) LOG_ERR("CARDS", "Clock not set from the network");
  HttpCardService service(std::move(cancelled));
  return flashcards::syncCards(service, FlashcardSession::PATHS);
}

flashcards::SyncNeed flashcardSync::sleepNeed() {
  if (!FLASHCARD_SYNC_STORE.isSet() || !FLASHCARD_SYNC_STORE.getSyncOnSleep()) return flashcards::SyncNeed::None;
  return flashcards::syncNeed(FlashcardSession::PATHS, FlashcardSession::now());
}

void flashcardSync::runOnSleep() {
  const std::string deck = deckToResume();
  const unsigned long startedAt = millis();
  const auto status = run([startedAt] { return millis() - startedAt > SLEEP_SYNC_LIMIT_MS; });
  LOG_INF("CARDS", "Sync on sleep: result=%d", static_cast<int>(status));
  // The deck is saved by its place in the file, which can change with the decks in Anki.
  if (APP_STATE.flashcardDeck >= 0 && deckToResume() != deck) {
    APP_STATE.flashcardDeck = -1;
    APP_STATE.saveToFile();
  }
}

#endif  // CROSSPOINT_FLASHCARDS
