#include <Epub/ReaderRenderSpec.h>
#include <gtest/gtest.h>

namespace {
// The signature as builds without CROSSPOINT_BIBLE compute it.
uint32_t stockSignature(const ReaderRenderSpec& spec) {
  uint32_t signature = 2166136261U;
  const uint32_t values[] = {2,
                             static_cast<uint32_t>(spec.fontId),
                             static_cast<uint32_t>(spec.lineCompression * 1000.0f),
                             static_cast<uint32_t>(spec.extraParagraphSpacing),
                             spec.paragraphIndentSpaces,
                             static_cast<uint8_t>(spec.characterSpacing),
                             spec.wordSpacingPercent,
                             spec.paragraphAlignment,
                             spec.viewportWidth,
                             spec.viewportHeight,
                             spec.hyphenationEnabled,
                             spec.embeddedStyle,
                             spec.imageRendering,
                             spec.focusReadingEnabled,
                             static_cast<uint8_t>(spec.publisherFonts)};
  for (const uint32_t value : values) signature = (signature ^ value) * 16777619U;
  return signature;
}
}  // namespace

TEST(BibleClippingSignature, ChangesOnlyWithHiddenVersesAndHeadingWeight) {
  ReaderRenderSpec spec;
  spec.fontId = 42;
  EXPECT_FALSE(spec.hideVerseNumbers);
  EXPECT_EQ(readerRenderSpecSignature(spec), stockSignature(spec));
  spec.hideVerseNumbers = true;
  EXPECT_NE(readerRenderSpecSignature(spec), stockSignature(spec));
  spec.hideVerseNumbers = false;
  spec.useDevotionalLayout();
  EXPECT_NE(readerRenderSpecSignature(spec), stockSignature(spec));
}
