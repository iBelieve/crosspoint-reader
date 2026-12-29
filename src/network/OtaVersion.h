#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ota_version {

// Returns N from the version suffix "-<name>.N", with letters only in the name and
// optional build metadata after it (e.g. "-ibelieve.42+05c6cf8"). Returns 0 for any
// other suffix; fork builds count from 1. The name can change without breaking updates.
inline uint32_t forkBuildNumber(const char* suffix) {
  if (*suffix != '-') return 0;
  const char* p = suffix + 1;
  while (std::isalpha(static_cast<unsigned char>(*p))) p++;
  if (p == suffix + 1 || *p != '.' || !std::isdigit(static_cast<unsigned char>(p[1]))) return 0;
  char* end = nullptr;
  const unsigned long number = std::strtoul(p + 1, &end, 10);
  return *end == '\0' || *end == '+' ? static_cast<uint32_t>(number) : 0;
}

// Returns true when `candidate` is strictly newer than `current` under SemVer
// precedence for major.minor.patch and pre-release vs stable (a.b.c-d < a.b.c).
// Build metadata (`+...`, e.g. `2.1.0+slim`) does not affect precedence.
// Fork builds differ: between two of them the higher build number is newer whatever
// the upstream version is, and a fork build is newer than any other build of the
// same major.minor.patch.
inline bool isNewerThan(const char* candidate, const char* current) {
  if (!candidate || !current || std::strcmp(candidate, current) == 0) return false;

  int candMajor = 0, candMinor = 0, candPatch = 0, candEnd = 0;
  int curMajor = 0, curMinor = 0, curPatch = 0, curEnd = 0;
  if (std::sscanf(candidate, "%d.%d.%d%n", &candMajor, &candMinor, &candPatch, &candEnd) != 3) return false;
  if (std::sscanf(current, "%d.%d.%d%n", &curMajor, &curMinor, &curPatch, &curEnd) != 3) return false;

  const uint32_t candBuild = forkBuildNumber(candidate + candEnd);
  const uint32_t curBuild = forkBuildNumber(current + curEnd);
  if (candBuild != 0 && curBuild != 0) return candBuild > curBuild;

  if (candMajor != curMajor) return candMajor > curMajor;
  if (candMinor != curMinor) return candMinor > curMinor;
  if (candPatch != curPatch) return candPatch > curPatch;

  if (candBuild != 0 || curBuild != 0) return candBuild != 0;

  const auto hasPrerelease = [](const char* suffix) {
    return suffix[0] == '-' && suffix[1] != '\0' && suffix[1] != '+';
  };
  return hasPrerelease(current + curEnd) && !hasPrerelease(candidate + candEnd);
}

}  // namespace ota_version
