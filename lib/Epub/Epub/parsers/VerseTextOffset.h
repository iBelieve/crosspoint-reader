#pragma once

#include <cstdint>
#include <optional>
#include <string>

// Maps between Bible verse numbers and offsets counted like ChapterHtmlSlimParser::visibleTextOffset.
// A verse number is the digits inside <span class="v">; its offset is that of its first digit.

// The last verse at or before `offset`, or 0 when none is.
int findVerseAtTextOffset(const std::string& htmlPath, uint32_t offset);

// Where `verse` starts, or the nearest earlier verse when it is absent.
std::optional<uint32_t> findVerseTextOffset(const std::string& htmlPath, int verse);
