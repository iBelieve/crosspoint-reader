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

// Turns an indexed dummy folder into a Bible folder, as an index from older firmware would hold it.
void renameIndexedFolder(const std::string& from, const std::string& to) {
  auto& bytes = fake::files[INDEX]->bytes;
  const auto at = std::search(bytes.begin(), bytes.end(), from.begin(), from.end());
  ASSERT_NE(at, bytes.end());
  ASSERT_EQ(from.size(), to.size());
  std::copy(to.begin(), to.end(), at);
  ASSERT_TRUE(Storage.rename(from.c_str(), to.c_str()));
}

class BibleLibrary : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    bookMetadata.clear();
  }
};
}  // namespace

TEST_F(BibleLibrary, SkipsOnlyTheTopLevelFolders) {
  EXPECT_FALSE(isLibraryBookFile("/Bibles/bsb.epub"));
  EXPECT_FALSE(isLibraryBookFile("/bibles/bsb.epub"));
  EXPECT_FALSE(isLibraryBookFile("/Bible/bsb.epub"));
  EXPECT_FALSE(isLibraryBookFile("/bible/bsb.epub"));
  for (const char* path : {"/Bibles/a.epub", "/bibles/b.epub", "/Bible/c.epub", "/bible/d.epub", "/books/Bibles/e.epub",
                           "/books/Bible/f.epub", "/Bibles-study/g.epub", "/Bible-study/h.epub"}) {
    fake::add(path, path);
  }
  build();
  auto found = paths(SortOrder::TitleAsc);
  std::sort(found.begin(), found.end());
  EXPECT_EQ(found, (std::vector<std::string>{"/Bible-study/h.epub", "/Bibles-study/g.epub", "/books/Bible/f.epub",
                                             "/books/Bibles/e.epub"}));
}

TEST_F(BibleLibrary, SkipsOnlyTheTopLevelDevotionals) {
  EXPECT_FALSE(isLibraryBookFile("/devotionals/2027.epub"));
  for (const char* path : {"/Devotionals/2027.epub", "/2027.epub", "/Books/Devotionals/2027.epub"}) {
    fake::add(path, path);
  }
  build();
  auto found = paths(SortOrder::TitleAsc);
  std::sort(found.begin(), found.end());
  EXPECT_EQ(found, (std::vector<std::string>{"/2027.epub", "/Books/Devotionals/2027.epub"}));
}

TEST_F(BibleLibrary, ReplacesAnOlderIndexAndKeepsArrivalOrder) {
  fake::add("/z.epub", "first");
  fake::add("/Biblex/bsb.epub", "bible text");
  build();
  fake::add("/a.epub", "second one");
  build();
  renameIndexedFolder("/Biblex", "/Bibles");

  LibraryIndexFile index;
  EXPECT_FALSE(index.open(INDEX));
  EXPECT_FALSE(index.isOpen());
  EXPECT_TRUE(index.predatesBibleFolders());
  build();
  EXPECT_TRUE(index.open(INDEX));
  EXPECT_FALSE(index.predatesBibleFolders());
  index.close();
  EXPECT_EQ(paths(SortOrder::RecentAsc), (std::vector<std::string>{"/z.epub", "/a.epub"}));
}

TEST_F(BibleLibrary, RejectsAnOlderIndexThatHoldsTheLegacyFolder) {
  fake::add("/z.epub", "first");
  fake::add("/Biblx/bsb.epub", "bible text");
  build();
  renameIndexedFolder("/Biblx", "/Bible");

  LibraryIndexFile index;
  EXPECT_FALSE(index.open(INDEX));
}

TEST_F(BibleLibrary, FindsTheFolderLateInALongTable) {
  for (int i = 0; i < 40; ++i) {
    const std::string folder = "/A" + std::string(30, 'a') + std::to_string(i);
    fake::add(folder + "/book.epub", folder);
  }
  build();
  EXPECT_EQ(paths(SortOrder::TitleAsc).size(), 40u);
  fake::add("/Biblex/more/bsb.epub", "bible text");
  build();
  renameIndexedFolder("/Biblex", "/Bibles");
  LibraryIndexFile index;
  EXPECT_FALSE(index.open(INDEX));
}
