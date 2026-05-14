#include "ui.h"
#include "bitmap_font.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

void ReaderUi::drawBoot(const String &message) {
  M5.Display.fillScreen(TFT_WHITE);
  M5.Display.setTextColor(TFT_BLACK, TFT_WHITE);
  M5.Display.setTextDatum(top_left);
  M5.Display.setFont(&fonts::FreeSansBold18pt7b);
  M5.Display.drawString("M5Paper TXT Reader", 24, 34);
  M5.Display.setFont(&fonts::FreeSans12pt7b);
  M5.Display.drawString("FW " + String(READER_FIRMWARE_VERSION), 24, 96);
  M5.Display.drawString(message, 24, 140);
}

void ReaderUi::drawBookList(const BookStorage &storage, int selected) {
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);

  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.drawString("Library", 24, 26);
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.drawRightString(storage.status(), canvas.width() - 24, 42);
  canvas.drawFastHLine(24, 82, canvas.width() - 48, TFT_BLACK);

  canvas.setFont(&fonts::FreeSans9pt7b);
  if (storage.bookCount() == 0) {
    canvas.drawString("Put UTF-8 .txt files in /books on the SD card.", 24, 130);
  }

  int y = 118;
  for (int i = 0; i < storage.bookCount() && i < 12; ++i) {
    const BookEntry &book = storage.bookAt(i);
    int rowH = 58;
    if (i == selected) {
      canvas.fillRect(24, y - 8, canvas.width() - 48, 46, TFT_BLACK);
      canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    } else {
      canvas.setTextColor(TFT_BLACK, TFT_WHITE);
    }
    ReaderFont.drawString(canvas, book.title, 36, y, i == selected ? TFT_WHITE : TFT_BLACK);
    canvas.drawRightString(String(book.size / 1024) + " KB", canvas.width() - 36, y);
    y += rowH;
  }

  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.drawFastHLine(24, 894, canvas.width() - 48, TFT_BLACK);
  canvas.drawString("G37 up/prev  G38 open/back  G39 down/next", 24, 916);
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();
}

void ReaderUi::drawReadingShell(M5Canvas &canvas, const BookEntry &book, uint32_t offset, uint32_t size, int pageTurns) {
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  ReaderFont.drawString(canvas, book.title, 24, 14, TFT_BLACK);
  int percent = size > 0 ? static_cast<int>((static_cast<uint64_t>(offset) * 100) / size) : 0;
  canvas.drawRightString(String(percent) + "%", canvas.width() - 24, 18);
  canvas.drawFastHLine(24, 44, canvas.width() - 48, TFT_BLACK);
  canvas.drawFastHLine(24, 900, canvas.width() - 48, TFT_BLACK);
  canvas.drawString("Offset " + String(offset), 24, 920);
  canvas.drawRightString("Turns " + String(pageTurns), canvas.width() - 24, 920);
}

void ReaderUi::drawMessage(const String &title, const String &body) {
  M5.Display.fillScreen(TFT_WHITE);
  M5.Display.setTextColor(TFT_BLACK, TFT_WHITE);
  M5.Display.setTextDatum(top_left);
  M5.Display.setFont(&fonts::FreeSansBold18pt7b);
  M5.Display.drawString(title, 24, 36);
  M5.Display.setFont(&fonts::FreeSans12pt7b);
  M5.Display.drawString(body, 24, 110);
}
