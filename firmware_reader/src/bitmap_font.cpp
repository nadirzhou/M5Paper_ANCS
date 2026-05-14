#include "bitmap_font.h"

extern const uint8_t readerFontMapStart[] asm("_binary_data_reader_font_map_bin_start");
extern const uint8_t readerFontMapEnd[] asm("_binary_data_reader_font_map_bin_end");
extern const uint8_t readerFontGlyphsStart[] asm("_binary_data_reader_font_glyphs_bin_start");

BitmapFont ReaderFont;

int BitmapFont::advance(uint32_t codepoint) const {
  if (codepoint == ' ') return 10;
  if (codepoint >= 0x20 && codepoint < 0x7F) return 14;
  return kGlyphWidth;
}

int BitmapFont::textWidth(const String &text) const {
  int width = 0;
  int index = 0;
  while (index < text.length()) {
    width += advance(decodeUtf8(text, index));
  }
  return width;
}

void BitmapFont::drawCodepoint(M5Canvas &canvas, uint32_t codepoint, int x, int y) const {
  int glyphIndex = findGlyph(codepoint);
  if (glyphIndex < 0) {
    glyphIndex = findGlyph('?');
  }
  if (glyphIndex < 0) {
    canvas.drawRect(x + 2, y + 2, kGlyphWidth - 4, kGlyphHeight - 4, TFT_BLACK);
    return;
  }

  const uint8_t *glyph = readerFontGlyphsStart + glyphIndex * kGlyphHeight * kGlyphStride;
  for (int row = 0; row < kGlyphHeight; ++row) {
    for (int col = 0; col < kGlyphWidth; ++col) {
      uint8_t packed = glyph[row * kGlyphStride + col / 2];
      uint8_t alpha = (col & 1) ? (packed & 0x0F) : (packed >> 4);
      if (alpha) {
        uint8_t level = 255 - alpha * 17;
        canvas.drawPixel(x + col, y + row, canvas.color888(level, level, level));
      }
    }
  }
}

void BitmapFont::drawString(M5Canvas &canvas, const String &text, int x, int y) const {
  int cursor = x;
  int index = 0;
  while (index < text.length()) {
    uint32_t codepoint = decodeUtf8(text, index);
    drawCodepoint(canvas, codepoint, cursor, y);
    cursor += advance(codepoint);
  }
}

int BitmapFont::findGlyph(uint32_t codepoint) const {
  const uint32_t *map = reinterpret_cast<const uint32_t *>(readerFontMapStart);
  int count = (readerFontMapEnd - readerFontMapStart) / sizeof(uint32_t);
  int lo = 0;
  int hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t value = map[mid];
    if (value == codepoint) return mid;
    if (value < codepoint) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return -1;
}

uint32_t BitmapFont::decodeUtf8(const String &text, int &index) const {
  uint8_t first = static_cast<uint8_t>(text[index++]);
  if (first < 0x80) return first;
  if ((first & 0xE0) == 0xC0 && index < text.length()) {
    return ((first & 0x1F) << 6) | (static_cast<uint8_t>(text[index++]) & 0x3F);
  }
  if ((first & 0xF0) == 0xE0 && index + 1 < text.length()) {
    uint32_t cp = (first & 0x0F) << 12;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 6;
    cp |= static_cast<uint8_t>(text[index++]) & 0x3F;
    return cp;
  }
  if ((first & 0xF8) == 0xF0 && index + 2 < text.length()) {
    uint32_t cp = (first & 0x07) << 18;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 12;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 6;
    cp |= static_cast<uint8_t>(text[index++]) & 0x3F;
    return cp;
  }
  return '?';
}
