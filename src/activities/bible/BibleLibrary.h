#pragma once

#include <BibleIndex.h>
#include <BibleRules.h>

#include <string>
#include <string_view>
#include <vector>

namespace bibleLibrary {

// Reads the index inside an EPUB without loading the book. Logs why it failed.
bool readIndex(const std::string& path, bible::Index& index);

// The Bibles directly inside /Bibles and the older /Bible folder, arranged by bible::arrangeVersions().
std::vector<bible::Version> findVersions(std::string_view keepPath = {});

// The Bible that Home opens; empty when none is installed.
std::string homePath();

// The book whose cover the sleep screen shows.
std::string sleepCoverPath(const std::string& openPath, bool fromReader);

}  // namespace bibleLibrary
