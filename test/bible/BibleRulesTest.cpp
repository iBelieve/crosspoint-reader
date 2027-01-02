#include <BibleRules.h>
#include <BibleVerses.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace bible;

namespace {
std::vector<MenuRow> rowsFor(const MenuRows offered, const size_t versions) {
  MenuRow rows[static_cast<size_t>(MenuRow::Count)];
  const size_t count = selectMenuRows(offered, versions, rows);
  return {rows, rows + count};
}

Version version(const std::string& file, const std::string& id) { return {"/Bibles/" + file, id, id + " title"}; }
}  // namespace

TEST(BibleMenu, LeavesOutRowsThatWouldLeaveAPlanReading) {
  MenuRow rows[static_cast<size_t>(MenuRow::Count)];
  const size_t count = selectMenuRows(0xFFFF, 2, rows, true);
  EXPECT_EQ(count, 10u);
  for (const MenuRow row : {MenuRow::ToggleBookmark, MenuRow::Bookmarks, MenuRow::ViewClippings, MenuRow::Sync}) {
    EXPECT_EQ(std::count(rows, rows + count, row), 0);
  }
}

TEST(BibleMenu, OrdersEveryRow) {
  const auto rows = rowsFor(0xFFFF, 2);
  ASSERT_EQ(rows.size(), 14u);
  for (size_t i = 0; i < rows.size(); ++i) EXPECT_EQ(static_cast<size_t>(rows[i]), i);
  EXPECT_EQ(rows.front(), MenuRow::GoToChapter);
  EXPECT_EQ(rows.back(), MenuRow::GoHome);
}

TEST(BibleMenu, LeavesOutRowsNotOffered) {
  const MenuRows offered = rowBit(MenuRow::GoHome) | rowBit(MenuRow::GoToChapter) | rowBit(MenuRow::TextSettings);
  EXPECT_EQ(rowsFor(offered, 1), (std::vector<MenuRow>{MenuRow::GoToChapter, MenuRow::VerseNumbers,
                                                       MenuRow::TextSettings, MenuRow::GoHome}));
  EXPECT_EQ(rowsFor(offered, 0).size(), 4u);
  EXPECT_EQ(rowsFor(offered | rowBit(MenuRow::Sync), 2),
            (std::vector<MenuRow>{MenuRow::GoToChapter, MenuRow::Version, MenuRow::VerseNumbers, MenuRow::TextSettings,
                                  MenuRow::Sync, MenuRow::GoHome}));
}

TEST(BibleMenu, KnowsWhichActionsNeedTheLayout) {
  for (const MenuRow row : {MenuRow::ToggleBookmark, MenuRow::LookUp, MenuRow::CreateClipping, MenuRow::Sync}) {
    EXPECT_TRUE(needsLayout(row));
  }
  for (const MenuRow row : {MenuRow::GoToChapter, MenuRow::TextSettings, MenuRow::Bookmarks, MenuRow::GoHome}) {
    EXPECT_FALSE(needsLayout(row));
  }
  EXPECT_FALSE(needsLayout(MenuRow::Sync, true));
  EXPECT_TRUE(needsLayout(MenuRow::ToggleBookmark, true));
}

TEST(BibleVersions, KeepsTheFolderNameOnTheCard) {
  EXPECT_EQ(versionPath("Bibles", "bsb.epub"), "/Bibles/bsb.epub");
  EXPECT_EQ(versionPath("bibles", "bsb.epub"), "/bibles/bsb.epub");
  EXPECT_EQ(versionPath("Bible", "bsb.epub"), "/Bible/bsb.epub");
  EXPECT_EQ(versionPath("bible", "bsb.epub"), "/bible/bsb.epub");
  EXPECT_EQ(versionPath("BIBLE", "kjv.epub"), "/BIBLE/kjv.epub");
  EXPECT_EQ(versionPath("", "bsb.epub"), "/Bibles/bsb.epub");
  EXPECT_EQ(versionPath("other", "bsb.epub"), "/Bibles/bsb.epub");
}

TEST(BibleVersions, AcceptsOnlyVisibleEpubs) {
  EXPECT_TRUE(isVersionFileName("bsb.epub"));
  EXPECT_TRUE(isVersionFileName("BSB.EPUB"));
  EXPECT_FALSE(isVersionFileName("._bsb.epub"));
  EXPECT_FALSE(isVersionFileName("notes.txt"));
  EXPECT_FALSE(isVersionFileName(""));
}

TEST(BibleVersions, SortsAndDropsDuplicates) {
  std::vector<Version> versions = {version("z.epub", "KJV"), version("b.epub", "BSB"), version("a.epub", "BSB"),
                                   version("c.epub", "V10"), version("d.epub", "V9")};
  arrangeVersions(versions);
  ASSERT_EQ(versions.size(), 4u);
  EXPECT_EQ(versions[0].path, "/Bibles/a.epub");
  EXPECT_EQ(versions[1].id, "KJV");
  EXPECT_EQ(versions[2].id, "V9");
  EXPECT_EQ(versionLabel(versions[1]), "KJV \xC2\xB7 KJV title");
}

TEST(BibleVersions, CapsTheList) {
  std::vector<Version> all;
  for (int i = 0; i < 10; ++i) all.push_back(version(std::to_string(i) + ".epub", "V" + std::to_string(i)));
  auto versions = all;
  arrangeVersions(versions);
  ASSERT_EQ(versions.size(), MAX_VERSIONS);
  EXPECT_EQ(versions.back().id, "V7");
  versions = all;
  arrangeVersions(versions, "/Bibles/9.epub");
  ASSERT_EQ(versions.size(), MAX_VERSIONS);
  EXPECT_EQ(versions.back().id, "V9");
  versions = all;
  arrangeVersions(versions, "V8");
  EXPECT_EQ(chooseVersion(versions, "V8"), static_cast<int>(MAX_VERSIONS) - 1);
}

TEST(BibleVersions, ChoosesTheRememberedVersion) {
  const std::vector<Version> versions = {version("a.epub", "BSB"), version("b.epub", "KJV")};
  EXPECT_EQ(chooseVersion(versions, "KJV"), 1);
  EXPECT_EQ(chooseVersion(versions, "EHV"), 0);
  EXPECT_EQ(chooseVersion(versions, ""), 0);
  EXPECT_EQ(chooseVersion({}, "KJV"), -1);
}

TEST(BibleVersions, ReusesTheCarriedVerseInItsChapter) {
  EXPECT_FALSE(CarriedVerse{}.holds(-1));
  const CarriedVerse carried{16, 4};
  EXPECT_TRUE(carried.holds(4));
  EXPECT_FALSE(carried.holds(5));
}

TEST(BibleSleepCover, ChoosesTheCover) {
  const auto second = [](const int i) { return i >= 1; };
  EXPECT_EQ(sleepCoverChoice(true, true, 3, second), -1);
  EXPECT_EQ(sleepCoverChoice(true, false, 3, second), 1);
  EXPECT_EQ(sleepCoverChoice(true, false, 1, second), -1);
  EXPECT_EQ(sleepCoverChoice(true, false, 0, second), -1);
  EXPECT_EQ(sleepCoverChoice(false, false, 3, second), -1);
}

TEST(BibleVerses, EncodesTheHeaderBit) {
  for (uint8_t value = 0; value <= 2; ++value) {
    EXPECT_EQ(encodeImageRendering(value, false), value);
    EXPECT_EQ(encodeImageRendering(value, true), 0x80 | value);
    EXPECT_EQ(encodeImageRendering(value, false, true), 0x40 | value);
    EXPECT_EQ(encodeImageRendering(value, true, true), 0xC0 | value);
    EXPECT_EQ(encodeImageRendering(value, false, false, true), 0x10 | value);
  }
}

TEST(BibleVerses, MatchesOnlyPoetryAndLists) {
  EXPECT_TRUE(isLineParagraph("p", "poetry"));
  EXPECT_TRUE(isLineParagraph("p", "list"));
  EXPECT_TRUE(isLineParagraph("p", "inset list"));
  EXPECT_FALSE(isLineParagraph("p", "inset"));
  EXPECT_FALSE(isLineParagraph("div", "poetry"));
  EXPECT_FALSE(isLineParagraph("p", ""));
  EXPECT_FALSE(isLineParagraph("p", "prose"));
}

TEST(BibleVerses, MatchesOnlyTheVerseWrapper) {
  const char* verse[] = {"id", "x", "class", "v", nullptr};
  const char* other[] = {"class", "vv", nullptr};
  const char* none[] = {nullptr};
  EXPECT_TRUE(isVerseSpan("span", verse));
  EXPECT_FALSE(isVerseSpan("sup", verse));
  EXPECT_FALSE(isVerseSpan("span", other));
  EXPECT_FALSE(isVerseSpan("span", none));
  EXPECT_FALSE(isVerseSpan("span", nullptr));
}

TEST(BibleVerses, MovesLineStartsBackToTheHiddenNumber) {
  HiddenVerses hidden;
  hidden.word(0);
  hidden.hide(10);
  hidden.word(13);
  hidden.word(20);
  hidden.hide(30);
  hidden.word(33);
  EXPECT_EQ(hidden.lineStart(0), 0u);
  EXPECT_EQ(hidden.lineStart(13), 10u);
  EXPECT_EQ(hidden.lineStart(20), 20u);
  EXPECT_EQ(hidden.lineStart(33), 30u);
  hidden.clear();
  EXPECT_EQ(hidden.lineStart(13), 13u);
}

TEST(BibleBookmarks, BelongToOnePage) {
  // Pages of 100 characters in chapter 4, each a tiny share of the Bible.
  const auto page = [](const int n) { return PagePlace{4, n, 3, static_cast<uint32_t>(n * 100)}; };
  const auto next = [](const int n) { return n < 2 ? std::optional<uint32_t>((n + 1) * 100) : std::nullopt; };
  const auto on = [&](const PagePlace& bookmark) {
    std::vector<int> pages;
    for (int n = 0; n < 3; ++n) {
      const float start = 0.5f + static_cast<float>(n) * 0.0001f;
      if (bookmarkOnPage(bookmark, page(n), next(n), start, start + 0.0001f)) pages.push_back(n);
    }
    return pages;
  };
  EXPECT_EQ(on({4, 1, 3, 100, 0.5001f}), std::vector<int>{1});
  // Laid out differently, so only the text's place counts.
  EXPECT_EQ(on({4, 1, 9, 199, 0.5f}), std::vector<int>{1});
  EXPECT_EQ(on({4, 8, 9, 950, 0.5f}), std::vector<int>{2});
  EXPECT_EQ(on({5, 1, 3, 100, 0.5001f}), std::vector<int>{});
  // Bookmarks without an offset.
  EXPECT_EQ(on({4, 2, 3, std::nullopt, 0.6f}), std::vector<int>{2});
  EXPECT_EQ(on({4, 4, 9, std::nullopt, 0.50015f}), std::vector<int>{1});
}

TEST(BibleBookmarks, MatchOnlyThePageStartWhenItsEndIsUnknown) {
  EXPECT_FALSE(bookmarkOnPage({4, 3, 9, 350}, {4, 1, 5, 100}, std::nullopt, 0.0f, 0.0f));
  EXPECT_TRUE(bookmarkOnPage({4, 1, 9, 100}, {4, 1, 5, 100}, std::nullopt, 0.0f, 0.0f));
}
