#if CROSSPOINT_BIBLE

#include "ContentFiles.h"

#include <BibleIndex.h>
#include <BibleRules.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "Sha256.h"
#include "activities/bible/BibleLibrary.h"
#include "activities/reader/ProgressFile.h"
#include "activities/readingplan/ReadingPlanStore.h"
#include "util/BookCacheUtils.h"

namespace {
constexpr size_t CHUNK_BYTES = 16 * 1024;
constexpr char CACHE_DIR[] = "/.crosspoint";
constexpr size_t MAX_PROGRESS_BYTES = 10;
}  // namespace

bool contentFiles::describe(const std::string& path, const uint32_t size, contentsync::Digest& digest,
                            const std::function<bool()>& cancelled) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("CONTENT", path, file)) return false;
  if (file.isDirectory() || file.fileSize64() != size) return false;
  const auto buffer = makeUniqueNoThrow<uint8_t[]>(CHUNK_BYTES);
  if (!buffer) {
    LOG_ERR("CONTENT", "OOM: %u bytes", static_cast<unsigned>(CHUNK_BYTES));
    return false;
  }
  Sha256 hash;
  for (size_t left = size; left > 0;) {
    if (cancelled()) return false;
    const int count = file.read(buffer.get(), std::min(left, CHUNK_BYTES));
    if (count <= 0) return false;
    hash.add(buffer.get(), static_cast<size_t>(count));
    left -= static_cast<size_t>(count);
  }
  digest = hash.finish();
  return true;
}

bool contentFiles::isReadable(const std::string& path) {
  if (bible::isBiblePath(path) && FsHelpers::hasEpubExtension(path)) {
    const auto index = makeUniqueNoThrow<bible::Index>();
    return index && bibleLibrary::readIndex(STAGED_PATH, *index);
  }
  return planStore::isReadable(path, STAGED_PATH);
}

bool contentFiles::install(const std::string& path) {
  // A changed file gets a new cache folder, so the saved page has to be carried over.
  uint8_t progress[MAX_PROGRESS_BYTES];
  int progressBytes = 0;
  std::string oldCache;
  if (FsHelpers::hasReflowableBookExtension(path) && Storage.exists(path.c_str())) {
    oldCache = Epub::findCachePath(path, CACHE_DIR);
    const std::string saved = oldCache + "/progress.bin";
    HalFile file;
    if (Storage.exists(saved.c_str()) && Storage.openFileForRead("CONTENT", saved, file)) {
      progressBytes = file.read(progress, sizeof(progress));
    }
  }

  const std::string folder = path.substr(0, path.rfind('/'));
  if (!Storage.ensureDirectoryExists(folder.c_str()) || !Storage.replaceFile(STAGED_PATH, path.c_str())) {
    LOG_ERR("CONTENT", "Could not replace %s", path.c_str());
    return false;
  }
  if (!oldCache.empty() && Storage.exists(oldCache.c_str()) && !Storage.removeDir(oldCache.c_str())) {
    LOG_ERR("CONTENT", "Could not remove %s", oldCache.c_str());
  }
  if (progressBytes > 0) {
    const std::string cache = Epub::findCachePath(path, CACHE_DIR);
    if (!Storage.ensureDirectoryExists(cache.c_str()) ||
        !ProgressFile::writeAtomic(cache, progress, static_cast<size_t>(progressBytes))) {
      LOG_ERR("CONTENT", "Could not keep the page of %s", path.c_str());
    }
  }
  if (library::isLibraryBookFile(path.c_str())) library::markLibraryIndexDirty();
  sleepImageChanged(path.c_str());
  return true;
}

#endif  // CROSSPOINT_BIBLE
