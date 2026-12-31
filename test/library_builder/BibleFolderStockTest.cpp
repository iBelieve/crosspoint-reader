#include <gtest/gtest.h>

#include "Epub.h"
#include "LibraryBuilder.h"
#include "LibraryIndexFile.h"

TEST(BibleFolderStock, IsIndexedWithoutTheBibleReader) {
  fake::reset();
  bookMetadata.clear();
  fake::add("/Bibles/bsb.epub");
  fake::add("/Bible/kjv.epub");
  library::BuildStats stats;
  ASSERT_TRUE(library::buildLibraryIndex("/", stats, true));
  library::LibraryIndexFile index;
  ASSERT_TRUE(index.open("/.crosspoint/library.idx"));
  EXPECT_EQ(index.bookCount(), 2u);
}
