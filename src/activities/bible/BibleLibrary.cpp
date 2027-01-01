#if CROSSPOINT_BIBLE

#include "BibleLibrary.h"

#include <DevotionalCalendar.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <ZipFile.h>

#include <cstdlib>

#include "BibleStore.h"
#include "RecentBooksStore.h"

namespace {
constexpr size_t NAME_BUFFER_SIZE = 256;
}  // namespace

bool bibleLibrary::readIndex(const std::string& path, bible::Index& index) {
  ZipFile zip(path);
  size_t size = 0;
  if (!zip.getInflatedFileSize(bible::INDEX_ENTRY, &size)) {
    LOG_INF("BIBLE", "No Bible index in %s", path.c_str());
    return false;
  }
  if (size == 0 || size > bible::MAX_INDEX_BYTES) {
    LOG_ERR("BIBLE", "Bible index in %s has %u bytes", path.c_str(), static_cast<unsigned>(size));
    return false;
  }
  uint8_t* data = zip.readFileToMemory(bible::INDEX_ENTRY, &size);
  if (!data) {
    LOG_ERR("BIBLE", "Could not read the Bible index in %s", path.c_str());
    return false;
  }
  const bible::IndexStatus status = index.parse({reinterpret_cast<const char*>(data), size});
  free(data);
  if (status != bible::IndexStatus::Ok) {
    LOG_ERR("BIBLE", "Bible index in %s rejected: %s", path.c_str(), bible::indexStatusName(status));
    return false;
  }
  return true;
}

std::vector<bible::Version> bibleLibrary::findVersions(const std::string_view keep) {
  std::vector<bible::Version> versions;
  const auto name = makeUniqueNoThrow<char[]>(NAME_BUFFER_SIZE);
  if (!name) {
    LOG_ERR("BIBLE", "OOM: file name buffer");
    return versions;
  }
  // The card may already have the older folder. Scan both, and keep the spelling on the card.
  // Invalid EPUB names are not kept, so a later Bible is still found.
  bible::Index index;
  for (const char* folderPath : {bible::FOLDER, bible::LEGACY_FOLDER}) {
    if (!Storage.exists(folderPath)) continue;
    auto dir = Storage.open(folderPath);
    if (!dir || !dir.isDirectory()) continue;
    const std::string folder(name.get(), dir.getName(name.get(), NAME_BUFFER_SIZE));
    dir.rewindDirectory();
    for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
      if (file.isDirectory()) continue;
      file.getName(name.get(), NAME_BUFFER_SIZE);
      if (!bible::isVersionFileName(name.get())) continue;
      std::string path = bible::versionPath(folder, name.get());
      if (readIndex(path, index)) versions.push_back({std::move(path), index.id(), index.title()});
    }
    dir.close();
  }
  bible::arrangeVersions(versions, keep);
  return versions;
}

std::string bibleLibrary::homePath() {
  const std::string& last = bibleStore::state().bible;
  const auto versions = findVersions(last);
  const int chosen = bible::chooseVersion(versions, last);
  return chosen < 0 ? std::string() : versions[chosen].path;
}

std::string bibleLibrary::sleepCoverPath(const std::string& openPath, const bool fromReader) {
  const auto& books = RECENT_BOOKS.getBooks();
  const bool setApart = bible::isBiblePath(openPath) || devotional::isDevotionalPath(openPath);
  const int chosen = bible::sleepCoverChoice(setApart, fromReader, RECENT_BOOKS.getCount(),
                                             [&books](const int i) { return !RecentBooksStore::isMissing(books[i]); });
  return chosen < 0 ? openPath : books[chosen].path;
}

#endif  // CROSSPOINT_BIBLE
