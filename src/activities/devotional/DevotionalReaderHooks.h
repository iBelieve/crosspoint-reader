#pragma once

#include <cstdint>
#include <string>

class Epub;

namespace devotionalReader {
// True when the card has a devotional for any year.
bool installed();
// The file for today's year, or the closest one. Without a clock, the last one read. Empty when none is installed.
std::string path();
// What to open instead of `path` when the reader resumes: in a new year, a devotional moves to its file.
std::string resumePath(const std::string& path);
// How far into the year the entry last read in `epub` is, in percent, or -1 when unknown.
int yearPercent(const Epub& epub);
// The next devotional reader opens on today's entry, wherever it was left.
void openToday();
// The date of today's readings as days since 1970, or -1 when the clock is not set.
int32_t today();
}  // namespace devotionalReader
