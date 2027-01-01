#include "CornerBadge.h"

#include <cmath>

namespace {
constexpr float INV_SQRT2 = 0.70710678f;
// White line that separates the ribbon from a dark cover.
constexpr float BORDER = 3.0f;
constexpr float PADDING = 7.0f;
// Room between the ends of the label and the edges of the image.
constexpr float END_MARGIN = 6.0f;
// Samples per axis for each pixel of the turned label.
constexpr int SAMPLES = 3;
}  // namespace

CornerBadge::CornerBadge(const uint8_t* label, const int labelWidth, const int labelHeight, const size_t labelRowBytes)
    : label_(label),
      labelWidth_(labelWidth),
      labelHeight_(labelHeight),
      labelRowBytes_(labelRowBytes),
      // At distance d from the corner the ribbon is 2d long, so the top of the label decides d.
      nearEdge_(static_cast<float>(labelWidth) / 2 + END_MARGIN - PADDING - BORDER),
      farEdge_(nearEdge_ + static_cast<float>(labelHeight) + 2 * (PADDING + BORDER)),
      size_(static_cast<int>(std::ceil(farEdge_ / INV_SQRT2))) {}

bool CornerBadge::isInk(const float x, const float y) const {
  const int column = static_cast<int>(std::floor(x));
  const int row = static_cast<int>(std::floor(y));
  if (column < 0 || row < 0 || column >= labelWidth_ || row >= labelHeight_) return false;
  return (label_[row * labelRowBytes_ + column / 8] & (0x80 >> (column % 8))) == 0;
}

CornerBadge::Pixel CornerBadge::at(const int fromRight, const int fromTop) const {
  const float right = static_cast<float>(fromRight) + 0.5f;
  const float top = static_cast<float>(fromTop) + 0.5f;
  const float across = (right + top) * INV_SQRT2;
  if (fromRight < 0 || fromTop < 0 || across < nearEdge_ || across >= farEdge_) return Pixel::None;
  if (across < nearEdge_ + BORDER || across >= farEdge_ - BORDER) return Pixel::White;

  // Count ink in a grid of samples, so the turned letters keep smooth edges.
  int ink = 0;
  for (int i = 0; i < SAMPLES; ++i) {
    for (int j = 0; j < SAMPLES; ++j) {
      const float sampleRight = right + (static_cast<float>(i) + 0.5f) / SAMPLES - 0.5f;
      const float sampleTop = top + (static_cast<float>(j) + 0.5f) / SAMPLES - 0.5f;
      const float x = (sampleTop - sampleRight) * INV_SQRT2 + static_cast<float>(labelWidth_) / 2;
      const float y = (sampleRight + sampleTop) * INV_SQRT2 - nearEdge_ - BORDER - PADDING;
      ink += isInk(x, y) ? 1 : 0;
    }
  }
  return ink * 2 > SAMPLES * SAMPLES ? Pixel::White : Pixel::Ribbon;
}
