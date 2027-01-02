#include "ContentSync.h"

#include <ArduinoJson.h>
#include <Logging.h>

#include <algorithm>
#include <utility>

namespace contentsync {
namespace {

constexpr int LIST_VERSION = 1;
constexpr int HTTP_OK = 200;
constexpr char HEX_DIGITS[] = "0123456789abcdef";

bool parseDigest(const std::string_view hex, Digest& digest) {
  if (hex.size() != 2 * digest.size()) return false;
  for (size_t i = 0; i < hex.size(); ++i) {
    const size_t value = std::string_view(HEX_DIGITS).find(hex[i]);
    if (value == std::string_view::npos) return false;
    digest[i / 2] = static_cast<uint8_t>((digest[i / 2] << 4) | value);
  }
  return true;
}

Status statusOf(const int http) {
  if (http == HTTP_OK) return Status::Ok;
  if (http == 0) return Status::NoReply;
  return http == 401 || http == 403 ? Status::WrongToken : Status::ServiceError;
}

bool isCurrent(Host& host, const Entry& entry) {
  Digest digest;
  return host.describe(entry.path, entry.size, digest) && digest == entry.digest;
}

Status update(Host& host, const Entry& entry, Result& result) {
  Entry got;
  bool saved = true;
  const int http = host.fetchFile(entry, got, saved);
  LOG_INF("CONTENT", "Fetched %s: HTTP %d, %u bytes", entry.path.c_str(), http, static_cast<unsigned>(got.size));
  if (!saved) return Status::StorageError;
  if (const Status status = statusOf(http); status != Status::Ok) return status;
  if (got.size != entry.size || got.digest != entry.digest) return Status::BadReply;
  if (!host.isReadable(entry.path)) {
    LOG_ERR("CONTENT", "This firmware cannot read the new %s", entry.path.c_str());
    ++result.unreadable;
    return Status::Ok;
  }
  if (!host.install(entry.path)) return Status::StorageError;
  ++result.updated;
  return Status::Ok;
}

}  // namespace

std::string toHex(const Digest& digest) {
  std::string hex;
  hex.reserve(2 * digest.size());
  for (const uint8_t byte : digest) {
    hex += HEX_DIGITS[byte >> 4];
    hex += HEX_DIGITS[byte & 0x0F];
  }
  return hex;
}

bool isAllowedPath(const std::string_view path) {
  if (path.size() > MAX_PATH_BYTES || !path.starts_with('/')) return false;
  int segments = 0;
  for (size_t start = 1; start <= path.size(); ++segments) {
    const std::string_view name = path.substr(start, path.find('/', start) - start);
    // FAT drops outer spaces and trailing dots, and "~" can name another file by its short alias.
    if (name.empty() || name.front() == '.' || name.front() == ' ' || name.back() == '.' || name.back() == ' ') {
      return false;
    }
    const bool usable = std::none_of(name.begin(), name.end(), [](const char c) {
      return static_cast<uint8_t>(c) < ' ' || c == 0x7F ||
             std::string_view("\\:*?\"<>|~").find(c) != std::string_view::npos;
    });
    if (!usable) return false;
    start += name.size() + 1;
  }
  return segments >= 2;
}

bool parseList(const std::string_view json, std::vector<Entry>& entries) {
  entries.clear();
  JsonDocument doc;
  if (const auto error = deserializeJson(doc, json.data(), json.size()); error) {
    LOG_ERR("CONTENT", "List not readable: %s", error.c_str());
    return false;
  }
  const JsonArrayConst files = doc["files"];
  if ((doc["version"] | 0) != LIST_VERSION || files.isNull() || files.size() > MAX_FILES) {
    LOG_ERR("CONTENT", "Unknown list format");
    return false;
  }
  entries.reserve(files.size());
  for (const JsonObjectConst file : files) {
    Entry entry;
    entry.path = file["path"] | "";
    entry.size = file["size"] | 0U;
    if (!isAllowedPath(entry.path) || entry.size == 0 || !parseDigest(file["sha256"] | "", entry.digest)) {
      LOG_ERR("CONTENT", "List entry refused: %s", entry.path.c_str());
      entries.clear();
      return false;
    }
    entries.push_back(std::move(entry));
  }
  return true;
}

Result sync(Host& host) {
  Result result;
  host.show(Step::List, nullptr, 0, 0);
  std::vector<Entry> entries;
  {
    std::string body;
    result.status = statusOf(host.fetchList(body));
    if (result.status != Status::Ok) return result;
    if (!parseList(body, entries)) {
      result.status = Status::BadReply;
      return result;
    }
  }

  std::vector<const Entry*> changed;
  changed.reserve(entries.size());
  for (size_t i = 0; i < entries.size(); ++i) {
    host.show(Step::Check, &entries[i].path, static_cast<int>(i) + 1, static_cast<int>(entries.size()));
    if (!isCurrent(host, entries[i])) changed.push_back(&entries[i]);
  }
  LOG_INF("CONTENT", "%u files listed, %u to fetch", static_cast<unsigned>(entries.size()),
          static_cast<unsigned>(changed.size()));

  for (size_t i = 0; i < changed.size() && result.status == Status::Ok; ++i) {
    host.show(Step::Download, &changed[i]->path, static_cast<int>(i) + 1, static_cast<int>(changed.size()));
    result.status = update(host, *changed[i], result);
    host.dropStaged();
  }
  return result;
}

}  // namespace contentsync
