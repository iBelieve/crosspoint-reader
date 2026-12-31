#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Epub.h"
#include "LibraryBuilder.h"
#include "LibraryIndexFile.h"

using namespace library;

namespace {
constexpr char INDEX[] = "/.crosspoint/library.idx";

std::vector<std::string> paths(const SortOrder order) {
  std::vector<std::string> out;
  LibraryIndexFile index;
  EXPECT_TRUE(index.open(INDEX));
  for (uint16_t row = 0; row < index.bookCount(); ++row) {
    ClixRecord record{};
    std::string path;
    EXPECT_TRUE(index.readRecord(index.ordinalForRow(order, row), record) && index.readPath(record, path));
    out.push_back(path);
  }
  return out;
}

void build() {
  BuildStats stats;
  ASSERT_TRUE(buildLibraryIndex("/", stats, true));
}

// Turns the indexed folder /Biblx into /Bible, as an index from older firmware would hold it.
void renameToBible() {
  auto& bytes = fake::files[INDEX]->bytes;
  const std::string from = "/Biblx";
  const auto at = std::search(bytes.begin(), bytes.end(), from.begin(), from.end());
  ASSERT_NE(at, bytes.end());
  at[5] = 'e';
  ASSERT_TRUE(Storage.rename("/Biblx", "/Bible"));
}

class BibleLibrary : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    bookMetadata.clear();
  }
};
}  // namespace

TEST_F(BibleLibrary, SkipsOnlyTheTopLevelFolder) {
  EXPECT_FALSE(isLibraryBookFile("/Bible/bsb.epub"));
  EXPECT_FALSE(isLibraryBookFile("/bible/bsb.epub"));
  for (const char* path : {"/Bible/a.epub", "/bible/b.epub", "/books/Bible/c.epub", "/Bible-study/d.epub"}) {
    fake::add(path, path);
  }
  build();
  auto found = paths(SortOrder::TitleAsc);
  std::sort(found.begin(), found.end());
  EXPECT_EQ(found, (std::vector<std::string>{"/Bible-study/d.epub", "/books/Bible/c.epub"}));
}

TEST_F(BibleLibrary, ReplacesAnOlderIndexAndKeepsArrivalOrder) {
  fake::add("/z.epub", "first");
  fake::add("/Biblx/bsb.epub", "bible text");
  build();
  fake::add("/a.epub", "second one");
  build();
  renameToBible();

  LibraryIndexFile index;
  EXPECT_FALSE(index.open(INDEX));
  EXPECT_FALSE(index.isOpen());
  build();
  EXPECT_EQ(paths(SortOrder::RecentAsc), (std::vector<std::string>{"/z.epub", "/a.epub"}));
}

TEST_F(BibleLibrary, FindsTheFolderLateInALongTable) {
  for (int i = 0; i < 40; ++i) {
    const std::string folder = "/A" + std::string(30, 'a') + std::to_string(i);
    fake::add(folder + "/book.epub", folder);
  }
  build();
  EXPECT_EQ(paths(SortOrder::TitleAsc).size(), 40u);
  fake::add("/Biblx/more/bsb.epub", "bible text");
  build();
  renameToBible();
  LibraryIndexFile index;
  EXPECT_FALSE(index.open(INDEX));
}
