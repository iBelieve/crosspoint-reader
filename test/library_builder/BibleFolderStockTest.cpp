#include <gtest/gtest.h>

#include "Epub.h"
#include "LibraryBuilder.h"
#include "LibraryIndexFile.h"

TEST(BibleFolderStock, IsIndexedWithoutTheBibleReader) {
  fake::reset();
  bookMetadata.clear();
  fake::add("/Bible/bsb.epub");
  library::BuildStats stats;
  ASSERT_TRUE(library::buildLibraryIndex("/", stats, true));
  library::LibraryIndexFile index;
  ASSERT_TRUE(index.open("/.crosspoint/library.idx"));
  EXPECT_EQ(index.bookCount(), 1u);
}
