#pragma once

#include <string>

namespace devotionalReader {
// True when the card has a devotional for any year.
bool installed();
// The file for today's year, or the closest one. Without a clock, the last one read. Empty when none is installed.
std::string path();
// What to open instead of `path` when the reader resumes: in a new year, a devotional moves to its file.
std::string resumePath(const std::string& path);
// The next devotional reader opens on today's entry, wherever it was left.
void openToday();
}  // namespace devotionalReader
