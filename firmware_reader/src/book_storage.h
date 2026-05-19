#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>

struct BookEntry {
  String title;
  String path;
  uint32_t size = 0;
  bool embedded = false;
  const uint8_t *embeddedData = nullptr;
};

class BookStorage {
 public:
  bool begin();
  void scanBooks();
  int bookCount() const;
  const BookEntry &bookAt(int index) const;
  File openBook(const BookEntry &book);
  int findBookByPath(const String &path) const;
  uint32_t loadOffset(const BookEntry &book);
  void saveOffset(const BookEntry &book, uint32_t offset);
  String loadLastBookPath();
  void saveLastBookPath(const BookEntry &book);
  String status() const;

 private:
  static constexpr int kMaxBooks = 48;
  BookEntry books_[kMaxBooks];
  int count_ = 0;
  String status_ = "SD not mounted";
  Preferences prefs_;

  void addBook(const String &path, uint32_t size);
  String titleFromPath(const String &path) const;
  String progressKey(const BookEntry &book) const;
};
