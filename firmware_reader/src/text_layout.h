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

struct PageText {
  static constexpr int kMaxLines = 24;
  PageLayout layout;
  String lines[kMaxLines];
  int lineCount = 0;

  void clear() {
    layout = PageLayout();
    lineCount = 0;
    for (int i = 0; i < kMaxLines; ++i) {
      lines[i] = "";
    }
  }
};

class TextLayout {
 public:
  void setMetrics(int x, int y, int width, int bottom, int lineHeight);
  PageLayout renderPage(M5Canvas &canvas, File &file, uint32_t offset);
  PageLayout renderPage(M5Canvas &canvas, const uint8_t *data, uint32_t size, uint32_t offset);
  PageLayout measurePage(File &file, uint32_t offset);
  PageLayout measurePage(const uint8_t *data, uint32_t size, uint32_t offset);
  bool buildPage(File &file, uint32_t offset, PageText &pageText);
  bool buildPage(const uint8_t *data, uint32_t size, uint32_t offset, PageText &pageText);
  PageLayout renderPage(M5Canvas &canvas, const PageText &pageText);

 private:
  int x_ = 28;
  int y_ = 56;
  int width_ = 484;
  int bottom_ = 874;
  int lineHeight_ = 31;

  int utf8Bytes(uint8_t first) const;
  int glyphWidth(const String &glyph) const;
  bool isBreakableAscii(char ch) const;
  PageLayout layoutFile(M5Canvas *canvas, File &file, uint32_t offset, PageText *pageText = nullptr);
  PageLayout layoutData(M5Canvas *canvas, const uint8_t *data, uint32_t size, uint32_t offset, PageText *pageText = nullptr);
  void appendLine(PageText *pageText, const String &line);
  String readGlyph(File &file);
  String readGlyph(const uint8_t *data, uint32_t size, uint32_t &position);
};
