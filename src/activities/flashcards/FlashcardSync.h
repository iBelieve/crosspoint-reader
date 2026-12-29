#pragma once

#include <CardSync.h>

#include <functional>

// Sends the saved answers and fetches new cards over a WiFi connection that is
// already up. No FlashcardSession may be open.
namespace flashcardSync {

// Blocks. `cancelled` is asked again and again meanwhile.
flashcards::SyncStatus run(std::function<bool()> cancelled);

// What the sync on the way into sleep has to do; None when it is switched off.
flashcards::SyncNeed sleepNeed();
void runOnSleep();

}  // namespace flashcardSync
