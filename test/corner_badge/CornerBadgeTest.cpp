#include <CornerBadge.h>
#include <gtest/gtest.h>

#include <vector>

namespace {
using Pixel = CornerBadge::Pixel;

constexpr int WIDTH = 64;
constexpr int HEIGHT = 20;
constexpr size_t ROW_BYTES = WIDTH / 8;

std::vector<uint8_t> blankLabel() { return std::vector<uint8_t>(ROW_BYTES * HEIGHT, 0xFF); }

void fillInk(std::vector<uint8_t>& label, const int x0, const int y0, const int x1, const int y1) {
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) label[y * ROW_BYTES + x / 8] &= ~(0x80 >> (x % 8));
  }
}

// Mean position of the label's ink, or {-1, -1} if none was drawn.
struct Spot {
  int count = 0;
  double right = -1;
  double top = -1;
};

Spot findInk(const std::vector<uint8_t>& label) {
  const CornerBadge badge(label.data(), WIDTH, HEIGHT, ROW_BYTES);
  const auto blank = blankLabel();
  const CornerBadge empty(blank.data(), WIDTH, HEIGHT, ROW_BYTES);
  Spot spot;
  double right = 0;
  double top = 0;
  for (int y = 0; y < badge.size(); ++y) {
    for (int x = 0; x < badge.size(); ++x) {
      if (badge.at(x, y) == empty.at(x, y)) continue;
      ++spot.count;
      right += x;
      top += y;
    }
  }
  if (spot.count > 0) {
    spot.right = right / spot.count;
    spot.top = top / spot.count;
  }
  return spot;
}

TEST(CornerBadge, LeavesTheCornerAndTheRestOfTheCoverAlone) {
  const auto label = blankLabel();
  const CornerBadge badge(label.data(), WIDTH, HEIGHT, ROW_BYTES);
  EXPECT_EQ(badge.at(0, 0), Pixel::None);
  EXPECT_EQ(badge.at(-1, 60), Pixel::None);
  for (int i = 0; i < badge.size() * 2; ++i) {
    EXPECT_EQ(badge.at(badge.size(), i), Pixel::None);
    EXPECT_EQ(badge.at(i, badge.size()), Pixel::None);
  }
}

TEST(CornerBadge, IsARibbonBetweenWhiteLines) {
  const auto label = blankLabel();
  const CornerBadge badge(label.data(), WIDTH, HEIGHT, ROW_BYTES);
  std::vector<Pixel> bands;
  for (int i = 0; i < badge.size(); ++i) {
    const Pixel pixel = badge.at(i, i);
    if (bands.empty() || bands.back() != pixel) bands.push_back(pixel);
  }
  EXPECT_EQ(bands, (std::vector<Pixel>{Pixel::None, Pixel::White, Pixel::Ribbon, Pixel::White, Pixel::None}));
}

TEST(CornerBadge, DrawsTheWholeLabel) {
  auto label = blankLabel();
  fillInk(label, 0, 0, WIDTH, HEIGHT);
  // Turning keeps the area; the edges may round a little either way.
  EXPECT_NEAR(findInk(label).count, WIDTH * HEIGHT, WIDTH * HEIGHT * 0.05);
}

TEST(CornerBadge, LabelReadsDownToTheRight) {
  auto start = blankLabel();
  fillInk(start, 0, 0, 8, HEIGHT);
  auto end = blankLabel();
  fillInk(end, WIDTH - 8, 0, WIDTH, HEIGHT);
  const Spot first = findInk(start);
  const Spot last = findInk(end);
  ASSERT_GT(first.count, 0);
  ASSERT_GT(last.count, 0);
  EXPECT_GT(first.right, last.right);
  EXPECT_LT(first.top, last.top);
  // Centered on the ribbon.
  EXPECT_NEAR(first.right, last.top, 1);
  EXPECT_NEAR(first.top, last.right, 1);
}

TEST(CornerBadge, TopOfTheLabelFacesTheCorner) {
  auto top = blankLabel();
  fillInk(top, 0, 0, WIDTH, 5);
  auto bottom = blankLabel();
  fillInk(bottom, 0, HEIGHT - 5, WIDTH, HEIGHT);
  const Spot upper = findInk(top);
  const Spot lower = findInk(bottom);
  ASSERT_GT(upper.count, 0);
  EXPECT_LT(upper.right + upper.top, lower.right + lower.top);
}
}  // namespace
