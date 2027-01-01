#pragma once

namespace devotionalReader {
// True when the devotional is on the card.
bool installed();
// The next devotional reader opens on today's entry, wherever it was left.
void openToday();
}  // namespace devotionalReader
