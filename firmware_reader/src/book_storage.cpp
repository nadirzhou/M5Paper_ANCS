#include "book_storage.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

bool BookStorage::begin() {
  SPI.begin(READER_SD_SCK, READER_SD_MISO, READER_SD_MOSI, READER_SD_CS);
  if (!SD.begin(READER_SD_CS, SPI, 25000000)) {
    status_ = "SD mount failed";
    return false;
  }
  if (!SD.exists(READER_BOOK_DIR)) {
    SD.mkdir(READER_BOOK_DIR);
  }
  prefs_.begin("reader", false);
  status_ = "SD ready";
  scanBooks();
  return true;
}

void BookStorage::scanBooks() {
  count_ = 0;
  File dir = SD.open(READER_BOOK_DIR);
  if (!dir || !dir.isDirectory()) {
    status_ = "Missing /books";
    return;
  }

  for (File file = dir.openNextFile(); file && count_ < kMaxBooks; file = dir.openNextFile()) {
    String name = file.name();
    if (!file.isDirectory() && name.endsWith(".txt")) {
      addBook(name.startsWith("/") ? name : String(READER_BOOK_DIR) + "/" + name, file.size());
    }
    file.close();
  }
  dir.close();
  status_ = String(count_) + " books";
}

int BookStorage::bookCount() const {
  return count_;
}

const BookEntry &BookStorage::bookAt(int index) const {
  return books_[index];
}

File BookStorage::openBook(const BookEntry &book) {
  return SD.open(book.path, FILE_READ);
}

uint32_t BookStorage::loadOffset(const BookEntry &book) {
  return prefs_.getUInt(progressKey(book).c_str(), 0);
}

void BookStorage::saveOffset(const BookEntry &book, uint32_t offset) {
  prefs_.putUInt(progressKey(book).c_str(), offset);
}

String BookStorage::status() const {
  return status_;
}

void BookStorage::addBook(const String &path, uint32_t size) {
  books_[count_].path = path;
  books_[count_].title = titleFromPath(path);
  books_[count_].size = size;
  count_++;
}

String BookStorage::titleFromPath(const String &path) const {
  int slash = path.lastIndexOf('/');
  String name = slash >= 0 ? path.substring(slash + 1) : path;
  if (name.endsWith(".txt")) {
    name.remove(name.length() - 4);
  }
  return name;
}

String BookStorage::progressKey(const BookEntry &book) const {
  uint32_t hash = 2166136261UL;
  for (int i = 0; i < book.path.length(); ++i) {
    hash ^= static_cast<uint8_t>(book.path[i]);
    hash *= 16777619UL;
  }
  return "b" + String(hash, HEX);
}

