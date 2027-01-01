#pragma once

#include <PlanGuide.h>

#include <string>

namespace planReader {
// The next reader of this Bible opens `key`. It goes on where that reading was left.
void request(const std::string& biblePath, readingplan::Key key);
// The device woke up in `path`. A Bible that was open for a reading returns to it.
void resume(const std::string& path);
// Forgets a request whose Bible did not open.
void cancel();
// True while a Bible is open for a reading.
bool reading();
}  // namespace planReader
