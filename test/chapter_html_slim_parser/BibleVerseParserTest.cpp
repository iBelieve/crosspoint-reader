#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/parsers/ChapterHtmlSlimParser.h>
#include <Epub/parsers/VerseTextOffset.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../ScopedTempDir.h"

namespace {

std::string verse(const int n) { return "<span class=\"v\"><sup>" + std::to_string(n) + "</sup>&#160;</span>"; }

struct Word {
  std::string text;
  uint32_t start;
  uint32_t end;
  int x;
  CssTextAlign align;
};

struct Layout {
  std::vector<Word> words;
  std::vector<uint32_t> pageStarts;

  std::string text() const {
    std::string out;
    for (const auto& w : words) out += (out.empty() ? "" : " ") + w.text;
    return out;
  }
  const Word& find(const std::string& text) const {
    for (const auto& w : words) {
      if (w.text == text) return w;
    }
    ADD_FAILURE() << "missing word " << text << " in " << this->text();
    static const Word none{};
    return none;
  }
};

class BibleVerseParser : public ::testing::Test {
 protected:
  ScopedTempDir tempDir;
  std::string path = (tempDir.path() / "chapter.xhtml").string();
  GfxRenderer renderer;
  CssParser css{tempDir.path().string()};
  uint8_t alignment = static_cast<uint8_t>(CssTextAlign::Left);
  bool bibleLayout = false;

  void loadCss(const std::string& rules) {
    const std::string cssPath = (tempDir.path() / "style.css").string();
    {
      HalFile output;
      ASSERT_TRUE(output.open(cssPath.c_str(), "wb"));
      output.write(rules.data(), rules.size());
    }
    HalFile input;
    ASSERT_TRUE(input.open(cssPath.c_str(), "rb"));
    ASSERT_EQ(css.loadFromStream(input), CssParser::ParseResult::Complete);
  }

  void write(const std::string& body) {
    std::ofstream(path) << "<html><head><title>Title</title></head><body>" << body << "</body></html>";
  }

  Layout layout(const bool hide, const bool embeddedStyle = true, const uint16_t height = 800) {
    Layout out;
    const auto collect = [&out](std::unique_ptr<Page> page, uint16_t, uint16_t, const uint32_t offset) {
      out.pageStarts.push_back(offset);
      for (const auto& element : page->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = *static_cast<const PageLine&>(*element).getBlock();
        for (uint16_t i = 0; i < block.wordCount(); ++i) {
          const auto range = block.wordSourceRange(i);
          if (std::string_view(block.wordText(i)) == " ") continue;  // a no-break space
          out.words.push_back({block.wordText(i), range.start, range.end, element->xPos + block.wordXpos(i),
                               block.getBlockStyle().alignment});
        }
      }
    };
    ChapterHtmlSlimParser parser(nullptr, path, renderer, 0, 1.0f, false, alignment, 480, height, false, false, collect,
                                 embeddedStyle, "", "", 0, {}, nullptr, embeddedStyle ? &css : nullptr);
    parser.setParagraphIndentSpaces(0);
    parser.setHideVerseNumbers(hide);
    parser.setBibleLayout(bibleLayout);
    EXPECT_TRUE(parser.parseAndBuildPages());
    return out;
  }
};

bool isNumber(const std::string& text) { return text.find_first_not_of("0123456789") == std::string::npos; }

}  // namespace

TEST_F(BibleVerseParser, MapsOffsetsToVersesAndBack) {
  // "Head" 0-3, "1" 4, space 5, "one" 6-8, space 9, "2" 10, space 11, "two" 12-14, "4" 15.
  write("<h3>Head</h3><p>" + verse(1) + "one " + verse(2) + "two</p><p>" + verse(4) + "four</p>");
  EXPECT_EQ(findVerseTextOffset(path, 1), 4u);
  EXPECT_EQ(findVerseTextOffset(path, 2), 10u);
  EXPECT_EQ(findVerseTextOffset(path, 4), 15u);
  EXPECT_EQ(findVerseTextOffset(path, 3), 10u);
  EXPECT_EQ(findVerseTextOffset(path, 99), 15u);
  EXPECT_FALSE(findVerseTextOffset(path, 0).has_value());

  EXPECT_EQ(findVerseAtTextOffset(path, 0), 0);
  EXPECT_EQ(findVerseAtTextOffset(path, 3), 0);
  EXPECT_EQ(findVerseAtTextOffset(path, 4), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 7), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 10), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, 13), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, 15), 4);
  EXPECT_EQ(findVerseAtTextOffset(path, 1000), 4);
}

TEST_F(BibleVerseParser, LookupIgnoresOtherMarkupAndMissingFiles) {
  write("<p><span class=\"x\">7</span><sup>8</sup><span class=\"v\"></span>&amp; &#8212;" + verse(119) + "text</p>");
  EXPECT_EQ(findVerseTextOffset(path, 119), 5u);
  EXPECT_EQ(findVerseAtTextOffset(path, 7), 119);
  EXPECT_EQ(findVerseAtTextOffset(path + ".missing", 7), 0);
  EXPECT_FALSE(findVerseTextOffset(path + ".missing", 1).has_value());
}

TEST_F(BibleVerseParser, HidesNumbersWithAndWithoutEmbeddedStyles) {
  write("<p>" + verse(1) + "alpha beta " + verse(2) + "gamma</p>");
  for (const bool styles : {true, false}) {
    const Layout shown = layout(false, styles);
    EXPECT_EQ(shown.find("1").start, 0u);
    EXPECT_EQ(shown.find("2").start, 13u);
    const Layout hidden = layout(true, styles);
    EXPECT_EQ(hidden.text(), "alpha beta gamma");
    EXPECT_EQ(hidden.find("alpha").x, shown.find("1").x);
  }
}

TEST_F(BibleVerseParser, LeavesUnmarkedElementsAlone) {
  write("<p><span>one</span> <span class=\"w\">two</span> three<sup>4</sup> <sup class=\"v\">5</sup></p>");
  const Layout shown = layout(false);
  EXPECT_EQ(shown.words.size(), 5u);
  EXPECT_EQ(layout(true).text(), shown.text());
}

TEST_F(BibleVerseParser, KeepsLeadingIndentation) {
  write("<p>" + verse(1) + "flush<br/>&#160;&#160;&#160;" + verse(2) + "indented</p>");
  const Layout hidden = layout(true);
  EXPECT_EQ(hidden.text(), "flush indented");
  EXPECT_GT(hidden.find("indented").x, hidden.find("flush").x);
}

TEST_F(BibleVerseParser, PagesStartingAtAVerseKeepTheirStart) {
  std::string body;
  for (int i = 1; i <= 60; ++i) body += "<p>" + verse(i) + "word</p>";
  write(body);
  const Layout shown = layout(false, true, 100);
  const Layout hidden = layout(true, true, 100);
  ASSERT_GT(shown.pageStarts.size(), 5u);
  EXPECT_EQ(hidden.pageStarts, shown.pageStarts);
}

TEST_F(BibleVerseParser, AgreesWithLookupInBothLayouts) {
  for (const char* name : {"bsb-JHN001.xhtml", "bsb-PSA001.xhtml", "kjv-ACT001.xhtml"}) {
    SCOPED_TRACE(name);
    path = std::string(BIBLE_FIXTURE_DIR) + "/" + name;
    const Layout shown = layout(false);
    const Layout hidden = layout(true);
    size_t next = 0;
    int verses = 0;
    ASSERT_GT(shown.words.size(), 2u);
    EXPECT_EQ(shown.words[1].text, "1");  // the chapter heading
    EXPECT_EQ(findVerseAtTextOffset(path, shown.words[1].start), 0);
    for (const auto& w : shown.words) {
      if (isNumber(w.text) && &w != &shown.words[1]) {
        const int n = std::stoi(w.text);
        EXPECT_EQ(findVerseTextOffset(path, n), w.start);
        EXPECT_EQ(findVerseAtTextOffset(path, w.start), n);
        ++verses;
        continue;
      }
      ASSERT_LT(next, hidden.words.size());
      const Word& h = hidden.words[next++];
      EXPECT_EQ(h.text, w.text);
      EXPECT_EQ(h.start, w.start);
      EXPECT_EQ(h.end, w.end);
      EXPECT_EQ(findVerseAtTextOffset(path, h.start), verses);
    }
    EXPECT_EQ(next, hidden.words.size());
    EXPECT_GT(verses, 1);
  }
}

TEST_F(BibleVerseParser, PoetryIsLeftAlignedInsteadOfJustified) {
  const std::string line = "alpha bravo charlie delta echo foxtrot golf hotel india juliet kilo lima mike november";
  write("<p>before</p><p class=\"poetry\">" + verse(1) + line + "<br/>after</p><p>prose</p>");
  bibleLayout = true;
  for (const auto setting : {CssTextAlign::Justify, CssTextAlign::None}) {
    alignment = static_cast<uint8_t>(setting);
    for (const bool styles : {true, false}) {
      for (const bool hide : {true, false}) {
        const Layout out = layout(hide, styles);
        EXPECT_EQ(out.find("before").align, CssTextAlign::Justify);
        EXPECT_EQ(out.find("alpha").align, CssTextAlign::Left);
        EXPECT_EQ(out.find("november").align, CssTextAlign::Left);
        EXPECT_EQ(out.find("after").align, CssTextAlign::Left);
        EXPECT_EQ(out.find("prose").align, CssTextAlign::Justify);
      }
    }
  }
}

TEST_F(BibleVerseParser, PoetryKeepsOtherAlignments) {
  write("<p class=\"poetry\">song</p>");
  bibleLayout = true;
  for (const auto setting : {CssTextAlign::Left, CssTextAlign::Center, CssTextAlign::Right}) {
    alignment = static_cast<uint8_t>(setting);
    EXPECT_EQ(layout(false).find("song").align, setting);
  }
}

TEST_F(BibleVerseParser, PoetryOverridesTheBooksJustification) {
  loadCss("body { text-align: justify; } p.poetry { text-align: justify; }");
  write("<p class=\"poetry\">song</p><p>prose</p>");
  bibleLayout = true;
  for (const auto setting : {CssTextAlign::Justify, CssTextAlign::None}) {
    alignment = static_cast<uint8_t>(setting);
    for (const bool styles : {true, false}) {
      const Layout out = layout(false, styles);
      EXPECT_EQ(out.find("song").align, CssTextAlign::Left);
      EXPECT_EQ(out.find("prose").align, CssTextAlign::Justify);
    }
  }
}

TEST_F(BibleVerseParser, PoetryOverridesInheritedJustification) {
  loadCss("div { text-align: justify; }");
  write("<div><p class=\"poetry\">song</p></div>");
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::None);
  EXPECT_EQ(layout(false).find("song").align, CssTextAlign::Left);
}

TEST_F(BibleVerseParser, PoetryStaysJustifiedOutsideBibles) {
  write("<p class=\"poetry\">song</p>");
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  EXPECT_EQ(layout(false).find("song").align, CssTextAlign::Justify);
}

TEST_F(BibleVerseParser, AlignsPoetryInConvertedChapters) {
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  path = std::string(BIBLE_FIXTURE_DIR) + "/kjv-ACT001.xhtml";
  const Layout out = layout(false);
  EXPECT_EQ(out.find("said,").align, CssTextAlign::Justify);
  EXPECT_EQ(out.find("go").align, CssTextAlign::Left);
  EXPECT_EQ(out.find("home.").align, CssTextAlign::Left);
}

TEST_F(BibleVerseParser, IgnoresTheNumberInAChapterHeading) {
  write("<h1>Psalm 119</h1><h3>Section 2</h3><p>" + verse(1) + "one " + verse(2) + "two</p>");
  for (const bool hide : {true, false}) {
    const Layout out = layout(hide);
    EXPECT_EQ(out.pageStarts, (std::vector<uint32_t>{0}));
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("Psalm").start), 0);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("119").start), 0);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("one").start), 1);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("two").start), 2);
    EXPECT_EQ(findVerseTextOffset(path, 2), out.find("two").start - 2);
  }
}
