#include <PngToBmpConverter.h>
#include <Print.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "HalDisplay.h"

namespace {
class CoverOutput final : public Print {
 public:
  std::vector<uint8_t> bytes;
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* data, size_t count) override {
    bytes.insert(bytes.end(), data, data + count);
    return count;
  }
  int32_t field(const size_t at) const {
    return static_cast<int32_t>(uint32_t{bytes[at]} | uint32_t{bytes[at + 1]} << 8 | uint32_t{bytes[at + 2]} << 16 |
                                uint32_t{bytes[at + 3]} << 24);
  }
};
}  // namespace

TEST(BibleCover, ConvertsToAFullScreenBitmap) {
  const PngTestDisplay saved = display;
  display = {800, 480};
  for (const char* name : {"bsb-cover.png", "kjv-cover.png"}) {
    const std::string path = std::string(BIBLE_FIXTURE_DIR) + "/" + name;
    HalFile file;
    ASSERT_TRUE(file.open(path.c_str(), "rb"));
    CoverOutput out;
    EXPECT_TRUE(PngToBmpConverter::pngFileToBmpStream(file, out, false)) << name;
    ASSERT_GT(out.bytes.size(), 54u);
    EXPECT_EQ(out.field(18), 480);
    EXPECT_EQ(out.field(22), -800);
  }
  display = saved;
}
