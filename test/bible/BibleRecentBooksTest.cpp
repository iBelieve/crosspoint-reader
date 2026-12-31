#include <gtest/gtest.h>

#include "RecentBooksStore.h"

TEST(BibleRecentBooks, DropsSavedBibleEntriesOnLoad) {
  JsonDocument doc;
  ASSERT_FALSE(deserializeJson(doc, R"({"books":[{"path":"/z.epub"},{"path":"/Bible/bsb.epub"},
    {"path":"/a.epub"},{"path":"/bible/kjv.epub"},{"path":"/books/Bible/m.epub"}]})"));
  ASSERT_TRUE(RECENT_BOOKS.fromJson(doc.as<JsonVariantConst>()));
  RECENT_BOOKS.addBook("/Bible/bsb.epub", "Bible", "", "");
  const auto& books = RECENT_BOOKS.getBooks();
  ASSERT_EQ(books.size(), 3u);
  EXPECT_EQ(books[0].path, "/z.epub");
  EXPECT_EQ(books[1].path, "/a.epub");
  EXPECT_EQ(books[2].path, "/books/Bible/m.epub");
}
