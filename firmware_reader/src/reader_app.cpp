#include "reader_app.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

void ReaderApp::begin() {
  ui_.drawBoot("Mounting SD");
  storage_.begin();
  layout_.setMetrics(28, 62, M5.Display.width() - 56, 884, 32);
  drawLibrary();
}

void ReaderApp::update() {
  M5.update();
  int x = 0;
  int y = 0;
  if (readTouch(x, y)) {
    handleTouch(x, y);
  }
  delay(state_ == STATE_READING ? 90 : 140);
}

void ReaderApp::drawLibrary() {
  if (selectedBook_ >= storage_.bookCount()) {
    selectedBook_ = max(0, storage_.bookCount() - 1);
  }
  ui_.drawBookList(storage_, selectedBook_);
}

void ReaderApp::openSelectedBook() {
  if (storage_.bookCount() == 0) {
    return;
  }
  activeBook_ = selectedBook_;
  const BookEntry &book = storage_.bookAt(activeBook_);
  currentOffset_ = min(storage_.loadOffset(book), book.size);
  nextOffset_ = currentOffset_;
  previousCount_ = 0;
  pageTurns_ = 0;
  state_ = STATE_READING;
  drawCurrentPage(true);
}

void ReaderApp::drawCurrentPage(bool fullRefresh) {
  if (activeBook_ < 0 || activeBook_ >= storage_.bookCount()) {
    state_ = STATE_LIBRARY;
    drawLibrary();
    return;
  }

  const BookEntry &book = storage_.bookAt(activeBook_);

  M5.Display.setEpdMode(fullRefresh ? epd_quality : epd_fast);
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  canvas.setFont(&fonts::efontCN_24);

  ui_.drawReadingShell(canvas, book, currentOffset_, book.size, pageTurns_);
  PageLayout page;
  if (book.embedded) {
    page = layout_.renderPage(canvas, book.embeddedData, book.size, currentOffset_);
  } else {
    File file = storage_.openBook(book);
    if (!file) {
      canvas.deleteSprite();
      ui_.drawMessage("Open failed", book.path);
      return;
    }
    page = layout_.renderPage(canvas, file, currentOffset_);
    file.close();
  }
  nextOffset_ = page.nextOffset > currentOffset_ ? page.nextOffset : currentOffset_;
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();

  storage_.saveOffset(book, currentOffset_);
}

void ReaderApp::nextPage() {
  if (activeBook_ < 0 || nextOffset_ <= currentOffset_) {
    return;
  }
  rememberPrevious(currentOffset_);
  currentOffset_ = nextOffset_;
  pageTurns_++;
  drawCurrentPage(pageTurns_ % READER_FULL_REFRESH_EVERY == 0);
}

void ReaderApp::previousPage() {
  if (previousCount_ <= 0) {
    return;
  }
  currentOffset_ = previousOffsets_[--previousCount_];
  pageTurns_++;
  drawCurrentPage(true);
}

void ReaderApp::handleTouch(int x, int y) {
  if (state_ == STATE_LIBRARY) {
    if (storage_.bookCount() == 0) {
      storage_.scanBooks();
      drawLibrary();
      return;
    }
    if (x < M5.Display.width() / 4) {
      selectedBook_ = max(0, selectedBook_ - 1);
      drawLibrary();
      return;
    }
    if (x > M5.Display.width() * 3 / 4) {
      selectedBook_ = min(storage_.bookCount() - 1, selectedBook_ + 1);
      drawLibrary();
      return;
    }
    int row = (y - 110) / 58;
    if (row >= 0 && row < storage_.bookCount()) {
      selectedBook_ = row;
    }
    openSelectedBook();
    return;
  }

  if (y < 72) {
    state_ = STATE_LIBRARY;
    drawLibrary();
  } else if (x < M5.Display.width() / 3) {
    previousPage();
  } else if (x > M5.Display.width() * 2 / 3) {
    nextPage();
  } else {
    drawCurrentPage(true);
  }
}

bool ReaderApp::readTouch(int &x, int &y) {
  lgfx::touch_point_t points[1];
  int count = M5.Display.getTouchRaw(points, 1);
  if (!count) {
    return false;
  }
  if (millis() - lastTouchMs_ < 420) {
    return false;
  }
  lastTouchMs_ = millis();
  M5.Display.convertRawXY(points, count);
  x = points[0].x;
  y = points[0].y;
  return true;
}

void ReaderApp::rememberPrevious(uint32_t offset) {
  if (previousCount_ < static_cast<int>(sizeof(previousOffsets_) / sizeof(previousOffsets_[0]))) {
    previousOffsets_[previousCount_++] = offset;
    return;
  }
  for (int i = 1; i < previousCount_; ++i) {
    previousOffsets_[i - 1] = previousOffsets_[i];
  }
  previousOffsets_[previousCount_ - 1] = offset;
}
