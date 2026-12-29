#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

inline constexpr int O_RDWR = 1;
inline constexpr int O_CREAT = 2;

// In-memory SD card that can fail or lose power partway through a write.
namespace fake {
using Bytes = std::vector<uint8_t>;
inline std::map<std::string, std::shared_ptr<Bytes>> files;
inline std::set<std::string> folders;
inline int failReadAfter = -1;    // reads that still succeed, or -1
inline int64_t writeBudget = -1;  // bytes that still reach the card, or -1
inline bool failTruncate = false;
inline bool failClose = false;
inline bool failReplace = false;
inline bool failLookup = false;  // an unreadable directory: no file is found

inline void reset() {
  files.clear();
  folders = {"/flashcards"};
  failReadAfter = -1;
  writeBudget = -1;
  failTruncate = false;
  failClose = false;
  failReplace = false;
  failLookup = false;
}
}  // namespace fake

class HalFile {
 public:
  std::shared_ptr<fake::Bytes> bytes;
  size_t pos = 0;

  explicit operator bool() const { return isOpen(); }
  bool isOpen() const { return bytes != nullptr; }
  bool close() {
    if (!bytes) std::abort();  // the real one asserts
    bytes.reset();
    return !fake::failClose;
  }
  uint64_t fileSize64() const { return bytes->size(); }
  bool seekSet(const size_t offset) {
    if (offset > bytes->size()) return false;
    pos = offset;
    return true;
  }
  bool truncate(const uint64_t length) {
    if (fake::failTruncate || length > bytes->size()) return false;
    bytes->resize(static_cast<size_t>(length));
    pos = std::min(pos, bytes->size());
    return true;
  }
  int read(void* out, const size_t len) {
    if (fake::failReadAfter == 0) return -1;
    if (fake::failReadAfter > 0) fake::failReadAfter--;
    const size_t count = std::min(len, bytes->size() - pos);
    if (count > 0) std::memcpy(out, bytes->data() + pos, count);
    pos += count;
    return static_cast<int>(count);
  }
  size_t write(const void* data, const size_t len) {
    size_t count = len;
    if (fake::writeBudget >= 0) {
      count = std::min(count, static_cast<size_t>(fake::writeBudget));
      fake::writeBudget -= static_cast<int64_t>(count);
    }
    bytes->resize(std::max(bytes->size(), pos + count));
    if (count > 0) std::memcpy(bytes->data() + pos, data, count);
    pos += count;
    return count;
  }
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }
  bool exists(const char* path) const { return !fake::failLookup && fake::files.contains(path); }
  bool remove(const char* path) { return fake::files.erase(path) != 0; }
  bool rename(const char* from, const char* to) {
    if (!exists(from) || exists(to)) return false;
    fake::files[to] = fake::files[from];
    fake::files.erase(from);
    return true;
  }
  bool replaceFile(const char* from, const char* to) {
    if (fake::failReplace || !exists(from)) return false;
    fake::files[to] = fake::files[from];
    fake::files.erase(from);
    return true;
  }
  bool ensureDirectoryExists(const char* path) {
    if (fake::failLookup) return false;
    fake::folders.insert(path);
    return true;
  }
  HalFile open(const char* path, const int flags) {
    if (fake::failLookup) return HalFile();
    const std::string name(path);
    if (!fake::folders.contains(name.substr(0, name.rfind('/')))) return HalFile();
    if (!exists(path) && (flags & O_CREAT)) fake::files[path] = std::make_shared<fake::Bytes>();
    HalFile file;
    if (exists(path)) file.bytes = fake::files[path];
    return file;
  }
  bool openFileForRead(const char*, const char* path, HalFile& file) {
    file = open(path, 0);
    return file.isOpen();
  }
};

#define Storage HalStorage::getInstance()
