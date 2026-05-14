#include "text_layout.h"

void TextLayout::setMetrics(int x, int y, int width, int bottom, int lineHeight) {
  x_ = x;
  y_ = y;
  width_ = width;
  bottom_ = bottom;
  lineHeight_ = lineHeight;
}

PageLayout TextLayout::renderPage(M5Canvas &canvas, File &file, uint32_t offset) {
  PageLayout page;
  page.startOffset = offset;
  page.nextOffset = offset;
  page.eof = false;

  file.seek(offset);
  int y = y_;
  String line;
  uint32_t lastDrawableOffset = offset;

  while (file.available() && y + lineHeight_ <= bottom_) {
    lastDrawableOffset = file.position();
    String glyph = readGlyph(file);
    if (!glyph.length()) {
      break;
    }

    if (glyph == "\r") {
      continue;
    }
    if (glyph == "\n") {
      ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
      y += lineHeight_;
      line = "";
      page.renderedLines++;
      page.nextOffset = file.position();
      continue;
    }

    String candidate = line + glyph;
    if (line.length() == 0 || ReaderFont.textWidth(candidate) <= width_) {
      line = candidate;
      page.nextOffset = file.position();
      continue;
    }

    ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
    y += lineHeight_;
    page.renderedLines++;
    line = glyph;
    page.nextOffset = lastDrawableOffset;
    file.seek(lastDrawableOffset);
  }

  if (line.length() && y + lineHeight_ <= bottom_) {
    ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
    page.renderedLines++;
    page.nextOffset = file.position();
  }

  page.eof = !file.available();
  return page;
}

PageLayout TextLayout::renderPage(M5Canvas &canvas, const uint8_t *data, uint32_t size, uint32_t offset) {
  PageLayout page;
  page.startOffset = offset;
  page.nextOffset = offset;
  page.eof = false;

  uint32_t position = min(offset, size);
  int y = y_;
  String line;
  uint32_t lastDrawableOffset = position;

  while (position < size && y + lineHeight_ <= bottom_) {
    lastDrawableOffset = position;
    String glyph = readGlyph(data, size, position);
    if (!glyph.length()) {
      break;
    }

    if (glyph == "\r") {
      continue;
    }
    if (glyph == "\n") {
      ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
      y += lineHeight_;
      line = "";
      page.renderedLines++;
      page.nextOffset = position;
      continue;
    }

    String candidate = line + glyph;
    if (line.length() == 0 || ReaderFont.textWidth(candidate) <= width_) {
      line = candidate;
      page.nextOffset = position;
      continue;
    }

    ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
    y += lineHeight_;
    page.renderedLines++;
    line = glyph;
    page.nextOffset = lastDrawableOffset;
    position = lastDrawableOffset;
  }

  if (line.length() && y + lineHeight_ <= bottom_) {
    ReaderFont.drawString(canvas, line, x_, y, TFT_BLACK);
    page.renderedLines++;
    page.nextOffset = position;
  }

  page.eof = position >= size;
  return page;
}

int TextLayout::utf8Bytes(uint8_t first) const {
  if (first < 0x80) return 1;
  if ((first & 0xE0) == 0xC0) return 2;
  if ((first & 0xF0) == 0xE0) return 3;
  if ((first & 0xF8) == 0xF0) return 4;
  return 1;
}

bool TextLayout::isBreakableAscii(char ch) const {
  return ch == ' ' || ch == '-' || ch == '/' || ch == ',' || ch == '.';
}

String TextLayout::readGlyph(File &file) {
  if (!file.available()) {
    return "";
  }
  uint8_t first = file.read();
  String glyph;
  glyph += static_cast<char>(first);
  int bytes = utf8Bytes(first);
  for (int i = 1; i < bytes && file.available(); ++i) {
    glyph += static_cast<char>(file.read());
  }
  return glyph;
}

String TextLayout::readGlyph(const uint8_t *data, uint32_t size, uint32_t &position) {
  if (position >= size) {
    return "";
  }
  uint8_t first = data[position++];
  String glyph;
  glyph += static_cast<char>(first);
  int bytes = utf8Bytes(first);
  for (int i = 1; i < bytes && position < size; ++i) {
    glyph += static_cast<char>(data[position++]);
  }
  return glyph;
}
