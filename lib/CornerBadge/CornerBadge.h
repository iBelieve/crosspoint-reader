#pragma once

#include <cstddef>
#include <cstdint>

// A ribbon at 45 degrees across the top right corner of an image, with a label
// that runs down along it. Gives the part each pixel belongs to; the caller draws.
class CornerBadge {
 public:
  enum class Pixel : uint8_t { None, White, Ribbon };

  // `label` is a 1-bit image, packed from the top left with the high bit first
  // and 0 for ink. It must outlive the badge.
  CornerBadge(const uint8_t* label, int labelWidth, int labelHeight, size_t labelRowBytes);

  // Width and height of the square in the corner that holds the whole ribbon.
  int size() const { return size_; }

  // Both distances start at 0 for the pixel in the corner.
  Pixel at(int fromRight, int fromTop) const;

 private:
  bool isInk(float x, float y) const;

  const uint8_t* label_;
  int labelWidth_;
  int labelHeight_;
  size_t labelRowBytes_;
  // Distances of the ribbon's two edges from the corner, at a right angle to it.
  float nearEdge_;
  float farEdge_;
  int size_;
};
