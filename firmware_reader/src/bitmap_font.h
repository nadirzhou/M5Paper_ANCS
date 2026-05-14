#pragma once

#include <Arduino.h>
#include <M5Unified.h>

class BitmapFont {
 public:
  static constexpr int kGlyphWidth = 26;
  static constexpr int kGlyphHeight = 26;
  static constexpr int kGlyphStride = 13;
  static constexpr int kLineHeight = 38;

  int advance(uint32_t codepoint) const;
  int textWidth(const String &text) const;
  void drawCodepoint(M5Canvas &canvas, uint32_t codepoint, int x, int y) const;
  void drawString(M5Canvas &canvas, const String &text, int x, int y) const;

 private:
  int findGlyph(uint32_t codepoint) const;
  uint32_t decodeUtf8(const String &text, int &index) const;
};

extern BitmapFont ReaderFont;
