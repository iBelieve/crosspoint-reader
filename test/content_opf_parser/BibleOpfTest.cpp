#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ContentOpfParser.h"
#include "Epub/BookMetadataCache.h"

TEST(BibleOpf, ResolvesTheCoverAndStartsTheSpineAtTheFirstChapter) {
  std::ifstream in(BIBLE_FIXTURE_DIR "/bsb-content.opf");
  const std::string xml{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  ASSERT_FALSE(xml.empty());
  const std::string cachePath = "/cache";
  const std::string basePath;
  BookMetadataCache cache;
  ContentOpfParser parser(cachePath, basePath, xml.size(), &cache);
  ASSERT_TRUE(parser.setup());
  EXPECT_EQ(parser.write(reinterpret_cast<const uint8_t*>(xml.data()), xml.size()), xml.size());
  EXPECT_EQ(parser.coverItemHref, "cover.png");
  EXPECT_EQ(cache.spine, (std::vector<std::string>{"c/PSA001.xhtml", "c/PSA002.xhtml", "c/JHN001.xhtml"}));
}
