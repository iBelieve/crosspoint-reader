#include <gtest/gtest.h>

#include "RecentBooksStore.h"

TEST(BibleRecentBooks, DropsSavedBibleEntriesOnLoad) {
  JsonDocument doc;
  ASSERT_FALSE(deserializeJson(doc, R"({"books":[{"path":"/z.epub"},{"path":"/Bibles/bsb.epub"},
    {"path":"/a.epub"},{"path":"/bible/kjv.epub"},{"path":"/BIBLES/ehv.epub"},
    {"path":"/devotionals/2027.EPUB"},{"path":"/books/Bible/m.epub"},{"path":"/books/Bibles/n.epub"}]})"));
  ASSERT_TRUE(RECENT_BOOKS.fromJson(doc.as<JsonVariantConst>()));
  RECENT_BOOKS.addBook("/Bibles/bsb.epub", "Bible", "", "");
  RECENT_BOOKS.addBook("/Bible/kjv.epub", "Bible", "", "");
  RECENT_BOOKS.addBook("/Devotionals/2028.epub", "Devotional", "", "");
  const auto& books = RECENT_BOOKS.getBooks();
  ASSERT_EQ(books.size(), 4u);
  EXPECT_EQ(books[0].path, "/z.epub");
  EXPECT_EQ(books[1].path, "/a.epub");
  EXPECT_EQ(books[2].path, "/books/Bible/m.epub");
  EXPECT_EQ(books[3].path, "/books/Bibles/n.epub");
}
