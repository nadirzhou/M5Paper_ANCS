#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include "book_storage.h"
#include "device_status.h"

class ReaderUi {
 public:
  void drawBoot(const String &message);
  void drawBookList(const BookStorage &storage, int selected, int pageStart, const DeviceStatusSnapshot &status);
  void drawBookListSelection(const BookStorage &storage, int selected, int previousSelected, int pageStart);
  void drawReadingShell(M5Canvas &canvas, const BookEntry &book, uint32_t offset, uint32_t size,
                        const DeviceStatusSnapshot &status);
  void drawMessage(const String &title, const String &body);

 private:
  static constexpr int kBookListPageSize = 12;
  static constexpr int kBookListY = 36;
  static constexpr int kBookRowHeight = 72;

  void drawEdgeStatus(M5Canvas &canvas, const DeviceStatusSnapshot &status);
  void drawBookRow(M5Canvas &canvas, const BookEntry &book, bool selected, int y, int rowWidth) const;
  void pushBookRow(const BookStorage &storage, int bookIndex, int pageStart, bool selected);
  String ellipsize(const String &text, int maxWidth) const;
  String nextUtf8Token(const String &text, int &index) const;
  String storageStatusText(const BookStorage &storage) const;
  String bookCountText(int count) const;
};
