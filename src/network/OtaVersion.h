#pragma once

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace ota_version {

namespace detail {

// Largest value a major/minor/patch field may hold. Releases use small numbers,
// and the limit keeps the digit loop below from overflowing `unsigned`.
constexpr unsigned MAX_VERSION_FIELD = 999999u;

// Reads one decimal version field at `p`, leaving `p` after its digits. Rejects
// an empty field and anything above MAX_VERSION_FIELD.
inline bool readVersionField(const char*& p, unsigned& out) {
  if (*p < '0' || *p > '9') return false;
  unsigned value = 0;
  do {
    value = value * 10 + static_cast<unsigned>(*p - '0');
    if (value > MAX_VERSION_FIELD) return false;
    ++p;
  } while (*p >= '0' && *p <= '9');
  out = value;
  return true;
}

// Reads a leading "major.minor.patch" from `text`, with no sign, whitespace or
// empty field allowed, and points `suffix` at the first character after it.
inline bool readVersionTriple(const char* text, unsigned (&parts)[3], const char*& suffix) {
  const char* p = text;
  for (unsigned i = 0; i < 3; ++i) {
    if (i > 0) {
      if (*p != '.') return false;
      ++p;
    }
    if (!readVersionField(p, parts[i])) return false;
  }
  suffix = p;
  return true;
}

}  // namespace detail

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

  unsigned cand[3] = {0, 0, 0};
  unsigned cur[3] = {0, 0, 0};
  const char* candSuffix = nullptr;
  const char* curSuffix = nullptr;
  if (!detail::readVersionTriple(candidate, cand, candSuffix)) return false;
  if (!detail::readVersionTriple(current, cur, curSuffix)) return false;

  const uint32_t candBuild = forkBuildNumber(candSuffix);
  const uint32_t curBuild = forkBuildNumber(curSuffix);
  if (candBuild != 0 && curBuild != 0) return candBuild > curBuild;

  for (unsigned i = 0; i < 3; ++i) {
    if (cand[i] != cur[i]) return cand[i] > cur[i];
  }

  if (candBuild != 0 || curBuild != 0) return candBuild != 0;

  const auto hasPrerelease = [](const char* suffix) {
    return suffix[0] == '-' && suffix[1] != '\0' && suffix[1] != '+';
  };
  return hasPrerelease(curSuffix) && !hasPrerelease(candSuffix);
}

}  // namespace ota_version
