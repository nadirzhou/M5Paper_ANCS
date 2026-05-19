#include "text_layout.h"

void TextLayout::setMetrics(int x, int y, int width, int bottom, int lineHeight) {
  x_ = x;
  y_ = y;
  width_ = width;
  bottom_ = bottom;
  lineHeight_ = lineHeight;
}

PageLayout TextLayout::renderPage(M5Canvas &canvas, File &file, uint32_t offset) {
  return layoutFile(&canvas, file, offset);
}

PageLayout TextLayout::measurePage(File &file, uint32_t offset) {
  return layoutFile(nullptr, file, offset);
}

bool TextLayout::buildPage(File &file, uint32_t offset, PageText &pageText) {
  pageText.clear();
  pageText.layout = layoutFile(nullptr, file, offset, &pageText);
  return pageText.lineCount > 0 || pageText.layout.nextOffset > offset || pageText.layout.eof;
}

PageLayout TextLayout::renderPage(M5Canvas &canvas, const PageText &pageText) {
  int y = y_;
  for (int i = 0; i < pageText.lineCount; ++i) {
    ReaderFont.drawString(canvas, pageText.lines[i], x_, y);
    y += lineHeight_;
  }
  return pageText.layout;
}

PageLayout TextLayout::layoutFile(M5Canvas *canvas, File &file, uint32_t offset, PageText *pageText) {
  PageLayout page;
  page.startOffset = offset;
  page.nextOffset = offset;
  page.eof = false;
  if (pageText) {
    pageText->layout.startOffset = offset;
  }

  file.seek(offset);
  int y = y_;
  String line;
  uint32_t glyphOffset = offset;

  while (file.available() && y + lineHeight_ <= bottom_) {
    glyphOffset = file.position();
    String glyph = readGlyph(file);
    if (!glyph.length()) {
      break;
    }

    if (glyph == "\r") {
      continue;
    }
    if (glyph == "\n") {
      if (canvas) {
        ReaderFont.drawString(*canvas, line, x_, y);
      }
      appendLine(pageText, line);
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

    if (canvas) {
      ReaderFont.drawString(*canvas, line, x_, y);
    }
    appendLine(pageText, line);
    y += lineHeight_;
    page.renderedLines++;
    if (y + lineHeight_ > bottom_) {
      page.nextOffset = glyphOffset;
      break;
    }
    line = glyph;
    page.nextOffset = file.position();
  }

  if (line.length() && y + lineHeight_ <= bottom_) {
    if (canvas) {
      ReaderFont.drawString(*canvas, line, x_, y);
    }
    appendLine(pageText, line);
    page.renderedLines++;
    page.nextOffset = file.position();
  }

  page.eof = !file.available();
  return page;
}

PageLayout TextLayout::renderPage(M5Canvas &canvas, const uint8_t *data, uint32_t size, uint32_t offset) {
  return layoutData(&canvas, data, size, offset);
}

PageLayout TextLayout::measurePage(const uint8_t *data, uint32_t size, uint32_t offset) {
  return layoutData(nullptr, data, size, offset);
}

bool TextLayout::buildPage(const uint8_t *data, uint32_t size, uint32_t offset, PageText &pageText) {
  pageText.clear();
  pageText.layout = layoutData(nullptr, data, size, offset, &pageText);
  return pageText.lineCount > 0 || pageText.layout.nextOffset > offset || pageText.layout.eof;
}

PageLayout TextLayout::layoutData(M5Canvas *canvas, const uint8_t *data, uint32_t size, uint32_t offset, PageText *pageText) {
  PageLayout page;
  page.startOffset = offset;
  page.nextOffset = offset;
  page.eof = false;
  if (pageText) {
    pageText->layout.startOffset = offset;
  }

  uint32_t position = min(offset, size);
  int y = y_;
  String line;
  uint32_t glyphOffset = position;

  while (position < size && y + lineHeight_ <= bottom_) {
    glyphOffset = position;
    String glyph = readGlyph(data, size, position);
    if (!glyph.length()) {
      break;
    }

    if (glyph == "\r") {
      continue;
    }
    if (glyph == "\n") {
      if (canvas) {
        ReaderFont.drawString(*canvas, line, x_, y);
      }
      appendLine(pageText, line);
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

    if (canvas) {
      ReaderFont.drawString(*canvas, line, x_, y);
    }
    appendLine(pageText, line);
    y += lineHeight_;
    page.renderedLines++;
    if (y + lineHeight_ > bottom_) {
      page.nextOffset = glyphOffset;
      break;
    }
    line = glyph;
    page.nextOffset = position;
  }

  if (line.length() && y + lineHeight_ <= bottom_) {
    if (canvas) {
      ReaderFont.drawString(*canvas, line, x_, y);
    }
    appendLine(pageText, line);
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

void TextLayout::appendLine(PageText *pageText, const String &line) {
  if (!pageText || pageText->lineCount >= PageText::kMaxLines) {
    return;
  }
  pageText->lines[pageText->lineCount++] = line;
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
