#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ChapterXPathResolver.h"

TEST(BibleXPath, RoundTripsInTheLastChapter) {
  // "1" 0, space 1, "Alpha" 2-6, "\n" 7, "2" 8, space 9, "Bravo" 10-14.
  std::vector<std::string> spine(1189);
  spine.back() =
      "<html><body><p><span class=\"v\"><sup>1</sup>&#160;</span>Alpha</p>\n"
      "<p><span class=\"v\"><sup>2</sup>&#160;</span>Bravo</p></body></html>";
  const auto epub = std::make_shared<Epub>(std::move(spine));
  for (const uint32_t offset : {8u, 12u}) {
    const std::string xpath = ChapterXPathResolver::findXPathForVisibleTextOffset(epub, 1188, offset);
    EXPECT_EQ(ChapterXPathResolver::spineIndexForXPath(xpath), 1188) << xpath;
    const auto back = ChapterXPathResolver::findVisibleTextOffsetForXPath(epub, 1188, xpath);
    ASSERT_TRUE(back.has_value()) << xpath;
    EXPECT_EQ(back->visibleTextOffset, offset) << xpath;
  }
}
