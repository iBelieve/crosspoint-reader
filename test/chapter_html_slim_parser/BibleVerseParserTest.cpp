#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/ReaderRenderSpec.h>
#include <Epub/parsers/ChapterHtmlSlimParser.h>
#include <Epub/parsers/VerseTextOffset.h>
#include <GfxRenderer.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "../ScopedTempDir.h"

extern bool breakEveryWordForTest;  // ParserLinkStubs.cpp

namespace {

std::string verse(const int n) { return "<span class=\"v\"><sup>" + std::to_string(n) + "</sup>&#160;</span>"; }

struct Word {
  std::string text;
  uint32_t start;
  uint32_t end;
  int x;
  int y;
  CssTextAlign align;
  float scale = 1.0f;
  EpdFontFamily::Style style = EpdFontFamily::REGULAR;
};

struct Layout {
  std::vector<Word> words;
  std::vector<uint32_t> pageStarts;

  std::string text() const {
    std::string out;
    for (const auto& w : words) out += (out.empty() ? "" : " ") + w.text;
    return out;
  }
  // Words on lines after the one holding `text`.
  std::vector<Word> after(const std::string& text) const {
    std::vector<Word> out;
    bool seen = false;
    for (const auto& w : words) {
      if (seen && w.text != " ") out.push_back(w);
      seen = seen || w.text == text;
    }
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
  bool devotionalLayout = false;
  bool hyphenation = false;
  bool extraSpacing = false;
  ChapterExcerpt excerpt;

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

  Layout layout(const bool hide, const bool embeddedStyle = true, const uint16_t height = 800,
                const uint8_t indent = 0) {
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
                               element->yPos, block.getBlockStyle().alignment, block.getBlockStyle().fontScale,
                               block.wordStyle(i)});
        }
      }
    };
    ReaderRenderSpec spec;
    spec.extraParagraphSpacing = extraSpacing;
    spec.paragraphIndentSpaces = indent;
    if (bibleLayout) spec.useBibleLayout();
    ChapterHtmlSlimParser parser(nullptr, path, renderer, 0, 1.0f, spec.extraParagraphSpacing, alignment, 480, height,
                                 hyphenation, false, collect, embeddedStyle, "", "", 0, {}, nullptr,
                                 embeddedStyle ? &css : nullptr);
    parser.setParagraphIndentSpaces(spec.paragraphIndentSpaces);
    parser.setHideVerseNumbers(hide);
    parser.setBibleLayout(bibleLayout);
    parser.setDevotionalLayout(devotionalLayout);
    parser.setExcerpt(excerpt);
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

  EXPECT_EQ(findVerseAtTextOffset(path, 0), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 3), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 4), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 7), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, 10), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, 13), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, 15), 4);
  EXPECT_EQ(findVerseAtTextOffset(path, 1000), 4);
}

TEST_F(BibleVerseParser, HeadingsAndIndentsBelongToTheNextVerse) {
  write("<p>" + verse(1) + "one</p><h3>Head</h3><p>&#160; " + verse(2) + "two</p><p>&#160;more</p><h3>End</h3>");
  const Layout out = layout(false);
  EXPECT_EQ(findVerseAtTextOffset(path, out.find("one").start), 1);
  EXPECT_EQ(findVerseAtTextOffset(path, out.find("Head").start), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, out.find("2").start - 2), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, out.find("more").start - 1), 2);
  EXPECT_EQ(findVerseAtTextOffset(path, out.find("End").start), 2);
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
    // Numbers before the first verse belong to headings.
    const auto firstVerse = findVerseTextOffset(path, 1);
    ASSERT_TRUE(firstVerse.has_value());
    for (const auto& w : shown.words) {
      if (isNumber(w.text) && w.start >= *firstVerse) {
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
      if (verses == 0) continue;  // chapter titles mix headings and plain paragraphs
      // A page that starts with a heading shows the verse below it first.
      const bool heading = (h.style & EpdFontFamily::BOLD) != 0;
      EXPECT_EQ(findVerseAtTextOffset(path, h.start), heading ? verses + 1 : verses) << h.text;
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

TEST_F(BibleVerseParser, RightToLeftPoetryStartsAtTheRight) {
  write("<p class=\"poetry\" dir=\"rtl\">one two</p><p class=\"poetry\">\u05D0\u05D1 \u05D2\u05D3</p>");
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  const Layout out = layout(true);
  ASSERT_EQ(out.words.size(), 4u);
  for (const Word& w : out.words) {
    EXPECT_EQ(w.align, CssTextAlign::Right) << w.text;
    EXPECT_GT(w.x, 240) << w.text;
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

TEST_F(BibleVerseParser, ConvertedPsalmTitleStartsAtTheMargin) {
  bibleLayout = true;
  path = std::string(BIBLE_FIXTURE_DIR) + "/bsb-PSA001.xhtml";
  const Layout out = layout(true, true, 800, 2);
  const int titleY = out.find("testing.").y;
  int titleStart = out.find("testing.").x;
  for (const auto& w : out.words) {
    if (w.y == titleY && w.x < titleStart) titleStart = w.x;
  }
  EXPECT_EQ(titleStart, 0);
  EXPECT_EQ(out.find("First").x, 0);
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
  write("<h2 class=\"chapter\">Psalm 119</h2><h3>Section 2</h3><p>" + verse(1) + "one " + verse(2) + "two</p>");
  bibleLayout = true;
  for (const bool hide : {true, false}) {
    const Layout out = layout(hide);
    EXPECT_EQ(out.pageStarts, (std::vector<uint32_t>{0}));
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("Psalm").start), 1);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("119").start), 1);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("one").start), 1);
    EXPECT_EQ(findVerseAtTextOffset(path, out.find("two").start), 2);
    EXPECT_EQ(findVerseTextOffset(path, 2), out.find("two").start - 2);
  }
}

TEST_F(BibleVerseParser, WrappedPoetryLinesKeepTheirIndent) {
  const std::string line = "alpha bravo charlie delta echo foxtrot golf hotel india juliet kilo lima mike";
  write("<p class=\"poetry\">" + line + "<br/>&#160;&#160;&#160;" + verse(2) + line + "</p><p>" + line + " omega</p>");
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  const auto nth = [](const Layout& out, const std::string& text, const int n) {
    int seen = 0;
    for (const auto& w : out.words) {
      if (w.text == text && ++seen == n) return w;
    }
    ADD_FAILURE() << "missing " << text << " #" << n;
    return out.words.front();
  };
  for (const bool hide : {true, false}) {
    SCOPED_TRACE(hide);
    const Layout out = layout(hide);
    const int margin = out.find("alpha").x;
    EXPECT_EQ(nth(out, "kilo", 1).x, margin);

    const Word& lineStart = hide ? nth(out, "alpha", 2) : out.find("2");
    EXPECT_GT(lineStart.x, margin);
    const Word& continued = hide ? nth(out, "kilo", 2) : nth(out, "juliet", 2);
    EXPECT_EQ(continued.y, lineStart.y + 16);
    EXPECT_EQ(continued.x, lineStart.x);

    EXPECT_EQ(nth(out, "kilo", 3).x, margin);
  }
}

TEST_F(BibleVerseParser, OnlyTheStylesheetSpacesABiblesHeadings) {
  loadCss("h2 { margin: 0; } h3 { margin: 0 0 1em 0; }");
  write("<h2>Psalm</h2><h3>Title</h3><p>one</p><p>two</p>");
  const auto gap = [this](const std::string& above, const std::string& below) {
    const Layout out = layout(false);
    return out.find(below).y - out.find(above).y;
  };
  extraSpacing = true;
  const int plain = gap("Psalm", "Title");
  bibleLayout = true;
  const int lines = gap("Psalm", "Title");
  EXPECT_LT(lines, plain);
  EXPECT_GT(gap("Title", "one"), gap("one", "two"));
  EXPECT_GT(gap("one", "two"), lines);
}

TEST_F(BibleVerseParser, JustifiedLinesKeepTheSameGapAfterEveryVerseNumber) {
  std::string body = "<p>";
  for (int i = 1; i <= 30; ++i)
    body += verse(i) + "alpha be gamma" + std::string(static_cast<size_t>(i % 7), 'x') + " ";
  write(body + "</p>");
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  const auto gaps = [this] {
    std::set<int> found;
    const Layout out = layout(false);
    for (size_t i = 0; i + 1 < out.words.size(); ++i) {
      const Word& number = out.words[i];
      if (!isNumber(number.text) || out.words[i + 1].y != number.y) continue;
      const int width = renderer.getTextAdvanceX(0, number.text.c_str(), number.style);
      found.insert(out.words[i + 1].x - number.x - width);
    }
    return found;
  };
  EXPECT_GT(gaps().size(), 1u);  // other books stretch them
  bibleLayout = true;
  const std::set<int> fixed = gaps();
  ASSERT_EQ(fixed.size(), 1u);
  EXPECT_GT(*fixed.begin(), 0);
  EXPECT_LE(*fixed.begin(), 4);
}

TEST_F(BibleVerseParser, PoetryInProseWrapsAtItsInlineMargin) {
  loadCss("p.inset { margin: 0 0 0 1em; }");
  const std::string line = "alpha bravo charlie delta echo foxtrot golf hotel india juliet kilo lima mike";
  write("<p>flush</p><p class=\"inset\">inset</p><p class=\"poetry\" style=\"margin-left: 1em\">start " + line +
        "</p>");
  bibleLayout = true;
  const Layout out = layout(false);
  const int margin = out.find("inset").x;
  EXPECT_GT(margin, out.find("flush").x);
  std::map<int, int> lineStarts;
  for (const auto& w : out.words) {
    if (w.y < out.find("start").y) continue;
    const auto [it, added] = lineStarts.emplace(w.y, w.x);
    if (!added) it->second = std::min(it->second, w.x);
  }
  EXPECT_GT(lineStarts.size(), 1u);
  for (const auto& [y, x] : lineStarts) EXPECT_EQ(x, margin) << y;
}

TEST_F(BibleVerseParser, InsetParagraphsAndListsKeepTheirMargin) {
  loadCss("p.inset { margin: 0 0 0 1.5em; } span.sc { font-variant: small-caps; }");
  const std::string line = "alpha bravo charlie delta echo foxtrot golf hotel india juliet kilo lima mike";
  write("<p>flush</p><p class=\"inset\">start " + line + "</p><p class=\"inset list\">call<br/>&#160;&#160;&#160;" +
        line + " <span class=\"sc\">Lord</span></p>");
  bibleLayout = true;
  const Layout out = layout(false);
  const int inset = out.find("start").x;
  EXPECT_GT(inset, out.find("flush").x);
  EXPECT_EQ(out.find("call").x, inset);
  std::map<int, int> lineStarts;
  for (const auto& w : out.words) {
    const auto [it, added] = lineStarts.emplace(w.y, w.x);
    if (!added) it->second = std::min(it->second, w.x);
  }
  // The inset paragraph wraps at its margin, the list line at its own indent.
  const int answer = out.words.back().x;
  ASSERT_GT(answer, inset);
  int insetLines = 0;
  int answerLines = 0;
  int answerStart = 0;
  for (const auto& [y, x] : lineStarts) {
    if (y <= out.find("flush").y) continue;
    if (y <= out.find("call").y) {
      EXPECT_EQ(x, inset) << y;
      ++insetLines;
    } else {
      if (answerLines++ == 0) answerStart = x;
      EXPECT_EQ(x, answerStart) << y;
    }
  }
  EXPECT_GT(insetLines, 2);
  EXPECT_GT(answerLines, 1);
  EXPECT_GT(answerStart, inset);
  EXPECT_NE(out.find("Lord").style & EpdFontFamily::SMALL_CAPS, 0);
}

TEST_F(BibleVerseParser, WrappedPoetryIndentSurvivesAPageBreak) {
  std::string body = "<p class=\"poetry\">&#160;&#160;&#160;";
  for (int i = 0; i < 40; ++i) body += "word ";
  write(body + "end</p>");
  bibleLayout = true;
  const Layout out = layout(true, true, 40);
  ASSERT_GT(out.pageStarts.size(), 1u);
  const int start = out.words.front().x;
  EXPECT_GT(start, 0);
  for (const auto& w : out.words) EXPECT_GE(w.x, start) << w.text;
}

TEST_F(BibleVerseParser, HyphenationKeepsTheWholeWidthOfAnIndentedPoetryLine) {
  bibleLayout = true;
  bool wrapped = false;
  for (int length = 1; !wrapped; ++length) {
    ASSERT_LT(length, 80);
    write("<p class=\"poetry\">first<br/>&#160;&#160;&#160;word " + std::string(length, 'x') + "</p>");
    const auto lastY = [&](const bool on) {
      hyphenation = on;
      return layout(false).words.back().y;
    };
    const int plain = lastY(false);
    EXPECT_EQ(lastY(true), plain) << length;
    wrapped = plain > 16;
  }
}

TEST_F(BibleVerseParser, PoetryListsAndCenteredTextAreNotHyphenated) {
  loadCss(".center { text-align: center; }");
  hyphenation = true;
  breakEveryWordForTest = true;
  const auto hyphenated = [&](const std::string& kind) {
    std::string body = "<p class=\"" + kind + "\">a ";
    for (int i = 0; i < 60; ++i) body += "sevenly ";
    write(body + "</p>");
    const Layout out = layout(false);
    return std::any_of(out.words.begin(), out.words.end(), [](const auto& w) { return w.text == "se-"; });
  };
  for (const bool devotional : {false, true}) {
    bibleLayout = !devotional;
    devotionalLayout = devotional;
    for (const auto align : {CssTextAlign::Justify, CssTextAlign::Left}) {
      alignment = static_cast<uint8_t>(align);
      EXPECT_TRUE(hyphenated("prose"));
      for (const char* kind : {"poetry", "list", "center"}) EXPECT_FALSE(hyphenated(kind)) << kind;
    }
  }
  breakEveryWordForTest = false;
}

TEST_F(BibleVerseParser, WrappedPoetryReachesTheRightMargin) {
  std::string body = "<p class=\"poetry\">&#160;&#160;&#160;";
  for (int i = 0; i < 20; ++i) body += "word ";
  write(body + "word</p>");
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::Right);
  const Layout out = layout(false);
  std::map<int, int> lineEnds;
  for (const auto& w : out.words) lineEnds[w.y] = std::max(lineEnds[w.y], w.x);
  ASSERT_GT(lineEnds.size(), 1u);
  for (const auto& [y, x] : lineEnds) EXPECT_EQ(x, lineEnds.begin()->second) << y;
}

TEST_F(BibleVerseParser, WrappedPoetryStaysAtTheMarginOutsideBibles) {
  std::string body = "<p class=\"poetry\">&#160;&#160;&#160;";
  for (int i = 0; i < 20; ++i) body += "word ";
  write(body + "end</p>");
  const Layout out = layout(false);
  EXPECT_GT(out.words.front().x, 0);
  bool wrapped = false;
  for (const auto& w : out.words) {
    if (w.y == out.words.front().y) continue;
    wrapped = true;
    EXPECT_LT(w.x, out.words.front().x);
    break;
  }
  EXPECT_TRUE(wrapped);
}

TEST_F(BibleVerseParser, AGapAloneSeparatesABiblesParagraphs) {
  loadCss("p { text-indent: 2em; } h3 { text-align: left; }");
  write(
      "<h3>Heading</h3><p>prose<br/>line</p><p class=\"poetry\">stanza</p><p class=\"psalm-title\">title</p>"
      "<p>after</p>");
  for (const uint8_t indent : {uint8_t{2}, PARAGRAPH_INDENT_BOOK_STYLE}) {
    for (const bool spacing : {false, true}) {
      SCOPED_TRACE(testing::Message() << "indent " << int{indent} << ", spacing " << spacing);
      extraSpacing = spacing;
      bibleLayout = false;
      const Layout ordinary = layout(false, true, 800, indent);
      EXPECT_GT(ordinary.find("prose").x, 0);
      EXPECT_GT(ordinary.find("stanza").x, 0);
      bibleLayout = true;
      const Layout bible = layout(false, true, 800, indent);
      for (const Word& word : bible.words) EXPECT_EQ(word.x, 0) << word.text;
      const int line = bible.find("line").y - bible.find("prose").y;
      EXPECT_GT(bible.find("stanza").y - bible.find("line").y, line);
      EXPECT_GT(bible.find("after").y - bible.find("title").y, line);
    }
  }
}

TEST_F(BibleVerseParser, StylesheetDecidesHeadingWeightAndTitleAlignment) {
  loadCss(
      "h2 { font-size: 1.2em; } h3 { font-size: 1em; text-align: left; } "
      "h4 { font-size: 1em; font-style: italic; font-weight: normal; text-align: left; } "
      "h4.letter { font-style: normal; font-weight: bold; text-align: center; } p.psalm-title { text-align: center; }");
  write(
      "<h2 class=\"chapter\">Genesis 1</h2><h3>Creation</h3><h4>First</h4><h4 class=\"letter\">ALEPH</h4>"
      "<p class=\"psalm-title\">Title</p><p>prose</p>");
  bibleLayout = true;
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  const Layout bible = layout(false);
  EXPECT_FLOAT_EQ(bible.find("Genesis").scale, 1.2f);
  EXPECT_EQ(bible.find("Genesis").align, CssTextAlign::Center);
  EXPECT_EQ(bible.find("Genesis").style, EpdFontFamily::BOLD);
  EXPECT_FLOAT_EQ(bible.find("Creation").scale, 1.0f);
  EXPECT_EQ(bible.find("Creation").align, CssTextAlign::Left);
  EXPECT_EQ(bible.find("Creation").style, EpdFontFamily::BOLD);
  EXPECT_EQ(bible.find("First").style, EpdFontFamily::ITALIC);
  EXPECT_EQ(bible.find("ALEPH").style, EpdFontFamily::BOLD);
  EXPECT_EQ(bible.find("ALEPH").align, CssTextAlign::Center);
  EXPECT_EQ(bible.find("Title").align, CssTextAlign::Center);
  EXPECT_EQ(bible.find("prose").align, CssTextAlign::Justify);

  // Other books follow the heading weight too, but keep the reader's alignment.
  bibleLayout = false;
  const Layout ordinary = layout(false);
  EXPECT_EQ(ordinary.find("First").style, EpdFontFamily::ITALIC);
  EXPECT_EQ(ordinary.find("Title").align, CssTextAlign::Justify);
}

TEST_F(BibleVerseParser, DevotionalHeadingsFollowTheCssWeight) {
  loadCss("h1 { font-weight: bold; } h2 { font-weight: normal; font-style: italic; }");
  write("<h1>Date</h1><h2>Theme</h2><h3>Plain</h3><p>Text</p>");
  devotionalLayout = true;
  const Layout devotional = layout(false);
  EXPECT_EQ(devotional.find("Date").style, EpdFontFamily::BOLD);
  EXPECT_EQ(devotional.find("Theme").style, EpdFontFamily::ITALIC);
  EXPECT_EQ(devotional.find("Plain").style, EpdFontFamily::BOLD);
  EXPECT_EQ(devotional.find("Text").style, EpdFontFamily::REGULAR);

  devotionalLayout = false;
  EXPECT_EQ(layout(false).find("Theme").style, EpdFontFamily::ITALIC);
}

TEST_F(BibleVerseParser, DevotionalIndentsOnlyProse) {
  loadCss("h2 { text-align: left; } p { text-indent: 2em; } p.poetry { text-align: justify; }");
  write("<h2>Theme</h2><p class=\"poetry\">song<br/>&#160;&#160;second</p><p>prose</p>");
  alignment = static_cast<uint8_t>(CssTextAlign::Left);
  for (const uint8_t indent : {uint8_t{3}, PARAGRAPH_INDENT_BOOK_STYLE}) {
    devotionalLayout = true;
    const Layout out = layout(false, true, 800, indent);
    EXPECT_EQ(out.find("Theme").x, 0);
    EXPECT_EQ(out.find("song").x, 0);
    EXPECT_EQ(out.find("song").align, CssTextAlign::Left);
    EXPECT_GT(out.find("second").x, 0);
    EXPECT_GT(out.find("prose").x, 0);
  }
  // Other books indent a left-aligned heading.
  devotionalLayout = false;
  EXPECT_GT(layout(false, true, 800, 3).find("Theme").x, 0);
}

TEST_F(BibleVerseParser, DevotionalPoetryWrapsAndKeepsStanzasApart) {
  const std::string line = "alpha bravo charlie delta echo foxtrot golf hotel india juliet kilo lima mike";
  write("<p class=\"poetry\">&#160;&#160;&#160;" + line + "</p><p class=\"poetry\">next</p><p>one</p><p>two</p>");
  devotionalLayout = true;
  for (const bool spacing : {true, false}) {
    extraSpacing = spacing;
    const Layout out = layout(false, true, 800, 2);
    EXPECT_GT(out.find("alpha").x, 0);
    EXPECT_EQ(out.find("kilo").x, out.find("alpha").x);
    const int stanzaGap = out.find("next").y - out.find("mike").y;
    const int proseGap = out.find("two").y - out.find("one").y;
    if (spacing) {
      EXPECT_EQ(stanzaGap, proseGap);
    } else {
      EXPECT_GT(stanzaGap, proseGap);
    }
  }
}

TEST_F(BibleVerseParser, DevotionalCssAlignsParagraphs) {
  loadCss("p.source { text-align: right; }");
  write("<p class=\"source\">Author</p><p>prose</p>");
  alignment = static_cast<uint8_t>(CssTextAlign::Justify);
  devotionalLayout = true;
  const Layout out = layout(false);
  EXPECT_EQ(out.find("Author").align, CssTextAlign::Right);
  EXPECT_EQ(out.find("prose").align, CssTextAlign::Justify);
}

namespace {
const std::string CHAPTER = "<h2 class=\"chapter\">Mark 1</h2>\n<h3>First</h3>\n<p>" + verse(1) + "one " + verse(2) +
                            "two</p>\n<h3>Second</h3>\n<p>" + verse(3) + "three</p>\n<p>" + verse(4) + "four " +
                            verse(6) + "six</p>\n<h3>Third</h3>\n<p>" + verse(7) + "seven</p>\n";
}  // namespace

TEST_F(BibleVerseParser, ExcerptKeepsItsVersesAndTheirHeadings) {
  write(CHAPTER);
  bibleLayout = true;
  const auto verses = [this](const int first, const int last) {
    const VerseRange range = findVerseRange(path, first, last);
    excerpt = {"", range.start, range.end};
    return layout(false).text();
  };
  EXPECT_EQ(verses(0, 0), layout(false).text());
  EXPECT_EQ(verses(1, 2), "Mark 1 First 1 one 2 two");
  EXPECT_EQ(verses(2, 3), "Mark 1 2 two Second 3 three");
  EXPECT_EQ(verses(3, 4), "Mark 1 Second 3 three 4 four");
  EXPECT_EQ(verses(4, 0), "Mark 1 4 four 6 six Third 7 seven");
  EXPECT_EQ(verses(0, 6), "Mark 1 First 1 one 2 two Second 3 three 4 four 6 six");
  // Verse 5 is missing from this Bible.
  EXPECT_EQ(verses(5, 5), "Mark 1");
  EXPECT_EQ(verses(5, 6), "Mark 1 6 six");
  EXPECT_EQ(verses(7, 99), "Mark 1 Third 7 seven");
  // The chapter ends before the first verse.
  EXPECT_EQ(verses(8, 9), "Mark 1");
  EXPECT_EQ(verses(8, 0), "Mark 1");
}

TEST_F(BibleVerseParser, ExcerptKeepsTheChaptersOffsets) {
  write(CHAPTER);
  bibleLayout = true;
  const Layout whole = layout(false);
  const VerseRange range = findVerseRange(path, 3, 4);
  excerpt = {"c. 970 BC", range.start, range.end};
  const Layout part = layout(false);
  EXPECT_EQ(part.find("three").start, whole.find("three").start);
  EXPECT_EQ(part.find("four").start, whole.find("four").start);
  EXPECT_LT(part.find("three").y, whole.find("three").y) << "the verses left out leave no gap";
  EXPECT_EQ(part.pageStarts, std::vector<uint32_t>{0});
}

TEST_F(BibleVerseParser, ExcerptStartsWithoutBlankLines) {
  write("<h2 class=\"chapter\">Luke 2</h2><p>" + verse(1) + "one</p><p class=\"poetry\">" + verse(2) +
        "two<br/>&#160;&#160;more<br/>\n" + verse(3) + "three<br/>" + verse(4) + "four</p>");
  bibleLayout = true;
  const VerseRange range = findVerseRange(path, 3, 0);
  excerpt = {"", range.start, range.end};
  const Layout part = layout(false);
  EXPECT_EQ(part.text(), "Luke 2 3 three 4 four");
  const int lineHeight = part.find("four").y - part.find("three").y;
  EXPECT_GT(lineHeight, 0);
  EXPECT_LT(part.find("three").y - part.find("Luke").y, 2 * lineHeight);
}

TEST_F(BibleVerseParser, SkippedHeadingsLeaveNoGapAfterTheFirstParagraph) {
  loadCss("h3 { margin: 0 0 3em 0; }");
  write("<h2 class=\"chapter\">John 6</h2><h3>Head</h3><p>" + verse(1) + "one</p><p>" + verse(2) + "two</p><p>" +
        verse(3) + "three</p><p>" + verse(4) + "four</p>");
  bibleLayout = true;
  const VerseRange range = findVerseRange(path, 2, 0);
  excerpt = {"", range.start, range.end};
  const Layout part = layout(false);
  EXPECT_EQ(part.find("three").y - part.find("two").y, part.find("four").y - part.find("three").y);
}

TEST_F(BibleVerseParser, NamesTheVersesOfAPartOfAChapter) {
  write(CHAPTER);
  const auto verses = [this](const int first, const int last) { return findVerseRange(path, first, last).verses; };
  EXPECT_EQ(verses(0, 0), "");
  EXPECT_EQ(verses(1, 7), "");
  EXPECT_EQ(verses(1, 0), "");
  EXPECT_EQ(verses(0, 99), "");
  EXPECT_EQ(verses(1, 2),
            "1\xE2\x80\x93"
            "2");
  EXPECT_EQ(verses(0, 2),
            "1\xE2\x80\x93"
            "2");
  EXPECT_EQ(verses(3, 3), "3");
  EXPECT_EQ(verses(3, 0),
            "3\xE2\x80\x93"
            "7");
  EXPECT_EQ(verses(3, 99),
            "3\xE2\x80\x93"
            "7");
  EXPECT_EQ(verses(7, 7), "7");
  EXPECT_EQ(verses(8, 9), "");
}

TEST_F(BibleVerseParser, TitleNamesTheVersesOfAnExcerpt) {
  write(CHAPTER);
  bibleLayout = true;
  const Layout whole = layout(false);
  const VerseRange range = findVerseRange(path, 3, 4);
  excerpt = {"c. 30 AD", range.start, range.end, range.verses};
  const Layout part = layout(false);
  // A line may break after the dash, so the range is two pieces.
  const std::string first = "1:3\xE2\x80\x93";
  EXPECT_EQ(part.text(), "Mark " + first + " 4 c. 30 AD Second 3 three 4 four");
  EXPECT_EQ(part.find(first).style, whole.find("Mark").style);
  EXPECT_EQ(part.find("4").style, whole.find("Mark").style);
  EXPECT_EQ(part.find("three").start, whole.find("three").start);
  // What the reader adds ends where the title does, so highlights and clippings of the text below leave it out.
  const uint32_t titleEnd = whole.find("1").end;
  EXPECT_EQ(part.find(first).start, whole.find("1").start);
  EXPECT_EQ(part.find(first).end, titleEnd);
  for (const char* added : {"4", "c.", "30", "AD"}) {
    EXPECT_EQ(part.find(added).start, titleEnd) << added;
    EXPECT_EQ(part.find(added).end, titleEnd) << added;
  }
  EXPECT_EQ(part.find("Second").start, whole.find("Second").start);
  EXPECT_EQ(part.find("Second").end, whole.find("Second").end);
  write("<h2 class=\"chapter\">Jude</h2><p>" + verse(1) + "one " + verse(2) + "two</p>");
  excerpt = {"", 0, ChapterExcerpt::TO_THE_END, "2"};
  EXPECT_EQ(layout(false).text(), "Jude 2 1 one 2 two");
}

TEST_F(BibleVerseParser, HiddenTitleLeavesTheTextItsOffsets) {
  loadCss("h2 { display: none; }");
  write(CHAPTER);
  bibleLayout = true;
  const Layout whole = layout(false);
  const VerseRange range = findVerseRange(path, 3, 4);
  excerpt = {"", range.start, range.end, range.verses};
  const Layout part = layout(false);
  EXPECT_EQ(part.text(), "Second 3 three 4 four");
  EXPECT_EQ(part.find("Second").end, whole.find("Second").end);
  EXPECT_EQ(part.find("three").end, whole.find("three").end);
}

TEST_F(BibleVerseParser, NoteStandsUnderTheChapterTitle) {
  loadCss("h2 { margin: 0 0 1em 0; } h3 { text-align: left; }");
  write(CHAPTER);
  bibleLayout = true;
  const Layout plain = layout(false);
  excerpt.note = "c. 970 BC";
  const Layout noted = layout(false);
  EXPECT_EQ(noted.text(), "Mark 1 c. 970 BC First" + plain.text().substr(std::string("Mark 1 First").size()));
  EXPECT_EQ(noted.find("c.").align, CssTextAlign::Center);
  EXPECT_EQ(noted.find("c.").style, EpdFontFamily::REGULAR);
  EXPECT_GT(noted.find("c.").y, noted.find("Mark").y);
  EXPECT_LT(noted.find("c.").y, noted.find("First").y);
  EXPECT_EQ(noted.find("seven").start, plain.find("seven").start);
}

TEST(ChapterExcerpt, SignatureTellsLayoutsApart) {
  EXPECT_EQ(ChapterExcerpt{}.signature(), 0u);
  const ChapterExcerpt dated{"c. 970 BC"};
  EXPECT_NE(dated.signature(), 0u);
  EXPECT_NE(dated.signature(), ChapterExcerpt{"c. 971 BC"}.signature());
  EXPECT_NE(dated.signature(), (ChapterExcerpt{"c. 970 BC", 5}).signature());
  EXPECT_NE((ChapterExcerpt{"", 5, 9, "1"}).signature(), (ChapterExcerpt{"", 5, 9, "2"}).signature());
  EXPECT_NE((ChapterExcerpt{"", 5}).signature(), (ChapterExcerpt{"", 0, 5}).signature());
}
