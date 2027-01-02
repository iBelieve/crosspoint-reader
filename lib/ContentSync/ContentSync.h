#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Keeps files on the SD card the same as on the owner's content service.
// See docs/content-sync.md.
namespace contentsync {

using Digest = std::array<uint8_t, 32>;  // SHA-256
std::string toHex(const Digest& digest);

struct Entry {
  std::string path;
  uint32_t size = 0;
  Digest digest{};
};

inline constexpr size_t MAX_LIST_BYTES = 64 * 1024;
inline constexpr size_t MAX_FILES = 256;
inline constexpr size_t MAX_PATH_BYTES = 200;

// False, with nothing in `entries`, unless every line of the service's list can be used.
bool parseList(std::string_view json, std::vector<Entry>& entries);
// A file the service may write: inside a folder, with no hidden or ambiguous name in its path.
bool isAllowedPath(std::string_view path);

enum class Step : uint8_t { List, Check, Download };

// What the sync needs from the reader and the network.
class Host {
 public:
  virtual ~Host() = default;
  // Each returns the HTTP status, or 0 when there was no complete reply. `saved` is false if the SD card failed.
  virtual int fetchList(std::string& body) = 0;
  // Saves the staged copy of a file. `got` describes what arrived.
  virtual int fetchFile(const Entry& entry, Entry& got, bool& saved) = 0;

  // False when the card has no such file, or it cannot be read.
  virtual bool describe(const std::string& path, uint32_t size, Digest& digest) = 0;
  // Whether this firmware can read the staged copy of `path`.
  virtual bool isReadable(const std::string& path) = 0;
  // Puts the staged copy in place of `path`.
  virtual bool install(const std::string& path) = 0;
  virtual void dropStaged() = 0;

  // `path` is null for the list. `number` counts from 1.
  virtual void show(Step step, const std::string* path, int number, int total) = 0;
};

enum class Status : uint8_t { Ok, NoReply, WrongToken, ServiceError, BadReply, StorageError };

struct Result {
  Status status = Status::Ok;
  int updated = 0;     // also counted when a later file failed
  int unreadable = 0;  // left alone, because this firmware cannot read the new version
};

// Downloads every listed file that differs from the one on the card. Files that are
// not listed are never touched, and stopping at any point leaves whole files.
Result sync(Host& host);

}  // namespace contentsync
