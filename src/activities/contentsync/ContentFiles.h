#pragma once

#include <ContentSync.h>

#include <cstdint>
#include <functional>
#include <string>

// The SD card side of content sync.
namespace contentFiles {

inline constexpr char STAGED_PATH[] = "/.crosspoint/content-sync.part";

// False when there is no such file of `size` bytes, it cannot be read, or `cancelled` says so.
bool describe(const std::string& path, uint32_t size, contentsync::Digest& digest,
              const std::function<bool()>& cancelled);
// Whether this firmware can read the staged file as `path`.
bool isReadable(const std::string& path);
// Puts the staged file in place of `path`. A book keeps its saved page.
bool install(const std::string& path);

}  // namespace contentFiles
