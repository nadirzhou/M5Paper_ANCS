#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include "book_storage.h"

class ReaderUi {
 public:
  void drawBoot(const String &message);
  void drawBookList(const BookStorage &storage, int selected);
  void drawReadingShell(M5Canvas &canvas, const BookEntry &book, uint32_t offset, uint32_t size, int pageTurns);
  void drawMessage(const String &title, const String &body);
};

