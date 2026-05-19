#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <SD.h>

class BitmapFont {
 public:
  static constexpr int kGlyphWidth = 29;
  static constexpr int kGlyphHeight = 40;
  static constexpr int kGlyphStride = 15;
  static constexpr int kLineHeight = 50;

  bool begin(const char *mapPath = "/fonts/reader_font_map.bin", const char *glyphPath = "/fonts/reader_font_glyphs.bin");
  int advance(uint32_t codepoint) const;
  int textWidth(const String &text) const;
  void drawCodepoint(M5Canvas &canvas, uint32_t codepoint, int x, int y) const;
  void drawString(M5Canvas &canvas, const String &text, int x, int y) const;

 private:
  static constexpr size_t kGlyphBytes = kGlyphHeight * kGlyphStride;
  static constexpr int kGlyphCacheSets = 256;
  static constexpr int kGlyphCacheWays = 4;
  static constexpr int kGlyphCacheEntries = kGlyphCacheSets * kGlyphCacheWays;

  struct GlyphCacheEntry {
    uint32_t codepoint = 0;
    uint32_t stamp = 0;
    bool valid = false;
  };

  uint32_t *sdMap_ = nullptr;
  int sdGlyphCount_ = 0;
  mutable File sdGlyphFile_;
  bool sdFontReady_ = false;
  mutable GlyphCacheEntry *glyphCacheMeta_ = nullptr;
  mutable uint8_t *glyphCacheData_ = nullptr;
  mutable uint32_t glyphCacheClock_ = 0;

  int findGlyph(const uint32_t *map, int count, uint32_t codepoint) const;
  int findEmbeddedGlyph(uint32_t codepoint) const;
  int findSdGlyph(uint32_t codepoint) const;
  bool readSdGlyph(int glyphIndex, uint8_t *buffer) const;
  bool initGlyphCache();
  void clearGlyphCache();
  const uint8_t *findCachedGlyph(uint32_t codepoint) const;
  void storeCachedGlyph(uint32_t codepoint, const uint8_t *glyph) const;
  void drawGlyph(M5Canvas &canvas, const uint8_t *glyph, int x, int y) const;
  uint32_t decodeUtf8(const String &text, int &index) const;
};

extern BitmapFont ReaderFont;
