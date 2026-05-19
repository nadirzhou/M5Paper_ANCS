#include "ui.h"
#include "bitmap_font.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

void ReaderUi::drawBoot(const String &message) {
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  ReaderFont.drawString(canvas, "墨水屏阅读器", 24, 34);
  canvas.setFont(&fonts::FreeSans12pt7b);
  canvas.drawString("版本 " + String(READER_FIRMWARE_VERSION), 24, 96);
  canvas.drawString(message, 24, 140);
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();
}

void ReaderUi::drawBookList(const BookStorage &storage, int selected, int pageStart, const DeviceStatusSnapshot &status) {
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);

  canvas.setFont(&fonts::FreeSans9pt7b);
  if (storage.bookCount() == 0) {
    ReaderFont.drawString(canvas, "还没有藏书", 38, 48);
    canvas.setFont(&fonts::FreeSans9pt7b);
    canvas.drawString("PUT /books/name.txt", 40, 100);
  }

  int rowWidth = M5.Display.width() - 24;
  for (int slot = 0; slot < kBookListPageSize; ++slot) {
    int bookIndex = pageStart + slot;
    if (bookIndex >= storage.bookCount()) {
      break;
    }
    drawBookRow(canvas, storage.bookAt(bookIndex), bookIndex == selected,
                kBookListY + slot * kBookRowHeight, rowWidth);
  }

  drawEdgeStatus(canvas, status);
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();
}

void ReaderUi::drawBookListSelection(const BookStorage &storage, int selected, int previousSelected, int pageStart) {
  M5.Display.setEpdMode(epd_fastest);
  pushBookRow(storage, previousSelected, pageStart, false);
  if (selected != previousSelected) {
    pushBookRow(storage, selected, pageStart, true);
  }
  M5.Display.waitDisplay();
}

void ReaderUi::drawBookRow(M5Canvas &canvas, const BookEntry &book, bool selected, int y, int rowWidth) const {
  canvas.fillRect(0, y, rowWidth, kBookRowHeight, TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  if (selected) {
    canvas.fillRect(28, y + 3, 4, 34, TFT_BLACK);
  }

  const int titleX = 48;
  const int titleW = rowWidth - titleX - 6;
  ReaderFont.drawString(canvas, ellipsize(book.title, titleW), titleX, y);
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.drawString("TXT / " + String(book.size / 1024) + " KB", 50, y + 38);
}

void ReaderUi::pushBookRow(const BookStorage &storage, int bookIndex, int pageStart, bool selected) {
  if (bookIndex < pageStart || bookIndex >= pageStart + kBookListPageSize || bookIndex >= storage.bookCount()) {
    return;
  }
  int rowWidth = M5.Display.width() - 24;
  int slot = bookIndex - pageStart;
  M5Canvas row(&M5.Display);
  row.createSprite(rowWidth, kBookRowHeight);
  drawBookRow(row, storage.bookAt(bookIndex), selected, 0, rowWidth);
  row.pushSprite(0, kBookListY + slot * kBookRowHeight);
  row.deleteSprite();
}

void ReaderUi::drawReadingShell(M5Canvas &canvas, const BookEntry &book, uint32_t offset, uint32_t size,
                                const DeviceStatusSnapshot &status) {
  drawEdgeStatus(canvas, status);
}

void ReaderUi::drawMessage(const String &title, const String &body) {
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  ReaderFont.drawString(canvas, title, 24, 36);
  canvas.setFont(&fonts::FreeSans12pt7b);
  canvas.drawString(body, 24, 110);
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();
}

void ReaderUi::drawEdgeStatus(M5Canvas &canvas, const DeviceStatusSnapshot &status) {
  String temperature = status.hasEnvironment ? String(status.temperatureC, 1) + " C" : "--.- C";
  String humidity = status.hasEnvironment ? String(status.humidity, 0) + "% RH" : "--% RH";
  String battery = status.hasBattery ? String(status.batteryLevel) + "%" : "--%";
  if (status.charging) {
    battery += " USB";
  }
  String text = temperature + "   " + humidity + "   " + battery;

  M5Canvas statusSprite(&canvas);
  statusSprite.setColorDepth(1);
  statusSprite.createSprite(190, 18);
  statusSprite.fillSprite(TFT_WHITE);
  statusSprite.setTextColor(TFT_BLACK, TFT_WHITE);
  statusSprite.setTextDatum(top_left);
  statusSprite.setFont(&fonts::Font0);
  statusSprite.drawString(text, 0, 4);
  statusSprite.setPivot(0, statusSprite.height());
  statusSprite.pushRotateZoom(&canvas, canvas.width() - 3, canvas.height() - 18, -90.0f, 1.0f, 1.0f, TFT_WHITE);
  statusSprite.deleteSprite();
}

String ReaderUi::ellipsize(const String &text, int maxWidth) const {
  if (ReaderFont.textWidth(text) <= maxWidth) {
    return text;
  }

  const String suffix = "...";
  const int suffixWidth = ReaderFont.textWidth(suffix);
  String result;
  int index = 0;
  while (index < text.length()) {
    String token = nextUtf8Token(text, index);
    if (ReaderFont.textWidth(result + token) + suffixWidth > maxWidth) {
      break;
    }
    result += token;
  }
  result.trim();
  if (!result.length()) {
    return suffix;
  }
  return result + suffix;
}

String ReaderUi::nextUtf8Token(const String &text, int &index) const {
  int start = index;
  uint8_t first = static_cast<uint8_t>(text[index++]);
  int extra = 0;
  if ((first & 0x80) == 0) {
    extra = 0;
  } else if ((first & 0xE0) == 0xC0) {
    extra = 1;
  } else if ((first & 0xF0) == 0xE0) {
    extra = 2;
  } else if ((first & 0xF8) == 0xF0) {
    extra = 3;
  }
  while (extra-- > 0 && index < text.length()) {
    ++index;
  }
  return text.substring(start, index);
}

String ReaderUi::storageStatusText(const BookStorage &storage) const {
  if (storage.status() == "SD not mounted") return "未检测到 SD 卡";
  if (storage.status() == "SD ready") return "SD 卡就绪";
  if (storage.status() == "No /books") return "没有 books 目录";
  if (storage.status().endsWith(" books")) {
    int count = storage.status().substring(0, storage.status().indexOf(' ')).toInt();
    return String(count) + " 本书";
  }
  return storage.status();
}

String ReaderUi::bookCountText(int count) const {
  if (count == 1) {
    return "共一册";
  }
  return "共 " + String(count) + " 册";
}
