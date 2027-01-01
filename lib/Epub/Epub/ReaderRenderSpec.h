#pragma once
#include <cstdint>

// Numeric indent widths use 0..5; PARAGRAPH_INDENT_BOOK_STYLE follows the book's CSS text-indent.
inline constexpr uint8_t PARAGRAPH_INDENT_BOOK_STYLE = UINT8_MAX;

// Which book-embedded (@font-face) fonts replace the reader font. Accents keeps the
// reader font wherever the book uses its body font.
enum class PublisherFonts : uint8_t { Off = 0, Accents = 1, All = 2 };

// The resolved text-rendering configuration a reader hands to the layout
// engine. Section-cache validation keys on every field: a section file built
// with a different spec is discarded and rebuilt.
//
// Build one via CrossPointSettings::readerRenderSpec(width, height), which
// fills every field: the settings-derived ones from the store, the viewport
// from the caller. Taking the viewport as arguments is what keeps a spec from
// existing in a half-filled state — the 0 defaults below are a last-resort
// backstop (a 0x0 viewport lays out nothing), not an invitation to omit it.
struct ReaderRenderSpec {
  int fontId = 0;
  float lineCompression = 1.0f;  // Multiplier of font size in pixels, independent of advanceY.
  bool extraParagraphSpacing = false;
  uint8_t paragraphIndentSpaces = 2;
  int8_t characterSpacing = 0;
  uint8_t wordSpacingPercent = 100;
  uint8_t paragraphAlignment = 0;
  uint16_t viewportWidth = 0;
  uint16_t viewportHeight = 0;
  bool hyphenationEnabled = false;
  bool embeddedStyle = true;
  uint8_t imageRendering = 0;
  bool focusReadingEnabled = false;
  PublisherFonts publisherFonts = PublisherFonts::Off;
#if CROSSPOINT_BIBLE
  bool hideVerseNumbers = false;
  bool bibleLayout = false;  // poetry paragraphs are never justified

  void useBibleLayout() {
    bibleLayout = true;
    embeddedStyle = true;  // a Bible's heading tags give no sizes, so its stylesheet always applies
    // A gap alone separates paragraphs, as in the BSB's PDF.
    extraParagraphSpacing = true;
    paragraphIndentSpaces = 0;
  }

  // The Bible's poetry and CSS rules, with the reader's settings for ordinary paragraphs.
  bool devotionalLayout = false;

  // ChapterExcerpt::signature() of the open chapter. It picks the cache file, so the file does not store it.
  uint32_t excerptSignature = 0;

  void useDevotionalLayout() {
    devotionalLayout = true;
    embeddedStyle = true;
  }
#endif
};

// Stable signature for clipping anchors. Page-local word ordinals are valid
// only for the exact layout that produced them.
inline uint32_t readerRenderSpecSignature(const ReaderRenderSpec& spec) {
  uint32_t signature = 2166136261U;
  const auto mix = [&signature](const uint32_t value) {
    signature ^= value;
    signature *= 16777619U;
  };
  // Bump when the same spec values lay out differently, so old clipping word ranges stop matching.
  constexpr uint32_t LAYOUT_SIGNATURE_VERSION = 2;
  mix(LAYOUT_SIGNATURE_VERSION);
  mix(static_cast<uint32_t>(spec.fontId));
  mix(static_cast<uint32_t>(spec.lineCompression * 1000.0f));
  mix(spec.extraParagraphSpacing);
  mix(spec.paragraphIndentSpaces);
  mix(static_cast<uint8_t>(spec.characterSpacing));
  mix(spec.wordSpacingPercent);
  mix(spec.paragraphAlignment);
  mix(spec.viewportWidth);
  mix(spec.viewportHeight);
  mix(spec.hyphenationEnabled);
  mix(spec.embeddedStyle);
  mix(spec.imageRendering);
  mix(spec.focusReadingEnabled);
  mix(static_cast<uint8_t>(spec.publisherFonts));
#if CROSSPOINT_BIBLE
  if (spec.hideVerseNumbers) mix(1);
  if (spec.devotionalLayout) mix(2);
  if (spec.excerptSignature != 0) mix(spec.excerptSignature);
#endif
  return signature == 0 ? 1 : signature;
}
