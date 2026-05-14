#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include <SD.h>
#include "bitmap_font.h"

struct PageLayout {
  uint32_t startOffset = 0;
  uint32_t nextOffset = 0;
  bool eof = false;
  int renderedLines = 0;
};

class TextLayout {
 public:
  void setMetrics(int x, int y, int width, int bottom, int lineHeight);
  PageLayout renderPage(M5Canvas &canvas, File &file, uint32_t offset);
  PageLayout renderPage(M5Canvas &canvas, const uint8_t *data, uint32_t size, uint32_t offset);

 private:
  int x_ = 28;
  int y_ = 56;
  int width_ = 484;
  int bottom_ = 874;
  int lineHeight_ = 31;

  int utf8Bytes(uint8_t first) const;
  int glyphWidth(const String &glyph) const;
  bool isBreakableAscii(char ch) const;
  String readGlyph(File &file);
  String readGlyph(const uint8_t *data, uint32_t size, uint32_t &position);
};
