#pragma once

#include <string>

namespace devotionalReader {
// True when the devotional is on the card.
bool installed();
// Its path, with the file name spelled as on the card: sync and bookmarks depend on the spelling.
std::string path();
// The next devotional reader opens on today's entry, wherever it was left.
void openToday();
}  // namespace devotionalReader
