#pragma once

#include <Arduino.h>
#include <M5Unified.h>

class BitmapFont {
 public:
  static constexpr int kGlyphWidth = 20;
  static constexpr int kGlyphHeight = 20;
  static constexpr int kGlyphStride = 3;
  static constexpr int kLineHeight = 26;

  int advance(uint32_t codepoint) const;
  int textWidth(const String &text) const;
  void drawCodepoint(M5Canvas &canvas, uint32_t codepoint, int x, int y, uint16_t color) const;
  void drawString(M5Canvas &canvas, const String &text, int x, int y, uint16_t color) const;

 private:
  int findGlyph(uint32_t codepoint) const;
  uint32_t decodeUtf8(const String &text, int &index) const;
};

extern BitmapFont ReaderFont;

