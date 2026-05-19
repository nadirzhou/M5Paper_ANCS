#include "reader_app.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_sleep.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

void ReaderApp::begin() {
  setupButtons();
  maintenanceUntilMs_ = millis() + kMaintenanceWindowMs;
  keepAwake(500);
  storage_.begin();
  ReaderFont.begin();
  serial_.begin();
  deviceStatus_.begin();
  const int horizontalMargin = 24;
  const int desiredLines = 18;
  const int textHeight = desiredLines * BitmapFont::kLineHeight;
  const int verticalMargin = max(0, (static_cast<int>(M5.Display.height()) - textHeight) / 2);
  const int textWidth = static_cast<int>(M5.Display.width()) - horizontalMargin * 2 + 2;
  layout_.setMetrics(horizontalMargin, verticalMargin, textWidth,
                     M5.Display.height() - verticalMargin, BitmapFont::kLineHeight);
  if (!restoreAfterDeepSleep()) {
    drawLibrary();
  }
  setCpuFrequencyMhz(40);
}

void ReaderApp::update() {
  bool activateMaintenance = false;
  bool storageChanged = serial_.update(storage_, maintenanceActive(), activateMaintenance);
  if (activateMaintenance) {
    maintenanceUntilMs_ = millis() + kMaintenanceSessionMs;
    keepAwake(kMaintenanceSessionMs);
  }
  if (storageChanged && state_ == STATE_LIBRARY) {
    drawLibrary();
  }
  updateButtons();
  handleButtons();
  idleSleep();
}

void ReaderApp::setupButtons() {
  pinMode(buttonPrev_.pin, INPUT);
  pinMode(buttonBack_.pin, INPUT);
  pinMode(buttonNext_.pin, INPUT);
  uint32_t now = millis();
  buttonPrev_.stablePressed = buttonPrev_.lastRawPressed = digitalRead(buttonPrev_.pin) == LOW;
  buttonBack_.stablePressed = buttonBack_.lastRawPressed = digitalRead(buttonBack_.pin) == LOW;
  buttonNext_.stablePressed = buttonNext_.lastRawPressed = digitalRead(buttonNext_.pin) == LOW;
  buttonPrev_.rawChangedMs = now;
  buttonBack_.rawChangedMs = now;
  buttonNext_.rawChangedMs = now;
  buttonPrev_.pressedSinceMs = buttonPrev_.stablePressed ? now : 0;
  buttonBack_.pressedSinceMs = buttonBack_.stablePressed ? now : 0;
  buttonNext_.pressedSinceMs = buttonNext_.stablePressed ? now : 0;
}

void ReaderApp::updateButtons() {
  uint32_t now = millis();
  updateButton(buttonPrev_, now);
  updateButton(buttonBack_, now);
  updateButton(buttonNext_, now);
}

void ReaderApp::updateButton(DirectButton &button, uint32_t now) {
  bool rawPressed = digitalRead(button.pin) == LOW;
  button.clicked = false;
  button.longClicked = false;
  if (rawPressed != button.lastRawPressed) {
    button.lastRawPressed = rawPressed;
    button.rawChangedMs = now;
    return;
  }
  if (rawPressed != button.stablePressed && now - button.rawChangedMs >= 25) {
    bool wasPressed = button.stablePressed;
    button.stablePressed = rawPressed;
    if (!wasPressed && button.stablePressed) {
      button.pressedSinceMs = now;
      button.longHandled = false;
      button.clicked = button.pin != buttonBack_.pin;
    } else if (wasPressed && !button.stablePressed) {
      button.clicked = button.pin == buttonBack_.pin && !button.longHandled;
      button.pressedSinceMs = 0;
      button.longHandled = false;
    }
  }
  if (button.stablePressed && !button.longHandled && button.pressedSinceMs &&
      now - button.pressedSinceMs >= 1500) {
    button.longClicked = true;
    button.longHandled = true;
  }
}

void ReaderApp::handleButtons() {
  if (buttonBack_.longClicked) {
    enterDeepSleep();
    return;
  }

  if (!buttonPrev_.clicked && !buttonBack_.clicked && !buttonNext_.clicked) {
    return;
  }
  keepAwake(300);

  if (state_ == STATE_LIBRARY) {
    if (buttonPrev_.clicked) {
      moveLibrarySelection(-1);
    } else if (buttonNext_.clicked) {
      moveLibrarySelection(1);
    } else if (buttonBack_.clicked) {
      openSelectedBook();
    }
    return;
  }

  if (buttonPrev_.clicked) {
    previousPage();
  } else if (buttonNext_.clicked) {
    nextPage();
  } else if (buttonBack_.clicked) {
    state_ = STATE_LIBRARY;
    drawLibrary();
  }
}

bool ReaderApp::restoreAfterDeepSleep() {
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT0) {
    return false;
  }

  String lastPath = storage_.loadLastBookPath();
  int index = storage_.findBookByPath(lastPath);
  if (index < 0) {
    return false;
  }

  selectedBook_ = index;
  activeBook_ = index;
  invalidatePageCaches();
  const BookEntry &book = storage_.bookAt(activeBook_);
  currentOffset_ = min(storage_.loadOffset(book), book.size);
  nextOffset_ = currentOffset_;
  previousCount_ = 0;
  pageTurns_ = 0;
  rebuildPreviousHistory(book);
  state_ = STATE_READING;
  drawCurrentPage(true);
  return true;
}

bool ReaderApp::maintenanceActive() const {
  return static_cast<int32_t>(maintenanceUntilMs_ - millis()) > 0;
}

void ReaderApp::keepAwake(uint32_t durationMs) {
  keepAwakeUntilMs_ = millis() + durationMs;
}

void ReaderApp::idleSleep() {
  if (maintenanceActive()) {
    delay(20);
    return;
  }

  if (static_cast<int32_t>(keepAwakeUntilMs_ - millis()) > 0) {
    delay(5);
    return;
  }

  if (digitalRead(buttonPrev_.pin) == LOW || digitalRead(buttonBack_.pin) == LOW || digitalRead(buttonNext_.pin) == LOW) {
    keepAwake(80);
    delay(5);
    return;
  }

  gpio_wakeup_enable(GPIO_NUM_37, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable(GPIO_NUM_38, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable(GPIO_NUM_39, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  uart_set_wakeup_threshold(UART_NUM_0, 3);
  esp_sleep_enable_uart_wakeup(UART_NUM_0);
  esp_light_sleep_start();
  gpio_wakeup_disable(GPIO_NUM_37);
  gpio_wakeup_disable(GPIO_NUM_38);
  gpio_wakeup_disable(GPIO_NUM_39);
  keepAwake(450);

  bool handledWakeClick = false;
  if (digitalRead(buttonPrev_.pin) == LOW) {
    markWakeClick(buttonPrev_);
    handledWakeClick = true;
  } else if (digitalRead(buttonBack_.pin) == LOW) {
    buttonBack_.lastRawPressed = true;
    buttonBack_.stablePressed = true;
    buttonBack_.clicked = false;
    buttonBack_.longClicked = false;
    buttonBack_.longHandled = false;
    buttonBack_.pressedSinceMs = millis();
    buttonBack_.rawChangedMs = millis();
  } else if (digitalRead(buttonNext_.pin) == LOW) {
    markWakeClick(buttonNext_);
    handledWakeClick = true;
  }
  if (handledWakeClick) {
    handleButtons();
  }
}

void ReaderApp::markWakeClick(DirectButton &button) {
  button.lastRawPressed = true;
  button.stablePressed = true;
  button.clicked = true;
  button.rawChangedMs = millis();
}

void ReaderApp::wakeDisplay() {
  M5.Display.powerSaveOff();
}

void ReaderApp::sleepDisplay() {
  M5.Display.waitDisplay();
  M5.Display.powerSaveOn();
}

void ReaderApp::drawLibrary() {
  wakeDisplay();
  setCpuFrequencyMhz(80);
  M5.Display.setEpdMode(epd_quality);
  if (selectedBook_ >= storage_.bookCount()) {
    selectedBook_ = max(0, storage_.bookCount() - 1);
  }
  if (selectedBook_ < libraryPageStart_ || selectedBook_ >= libraryPageStart_ + kLibraryPageSize) {
    libraryPageStart_ = (selectedBook_ / kLibraryPageSize) * kLibraryPageSize;
  }
  if (libraryPageStart_ >= storage_.bookCount()) {
    libraryPageStart_ = max(0, ((storage_.bookCount() - 1) / kLibraryPageSize) * kLibraryPageSize);
  }
  deviceStatus_.refresh();
  ui_.drawBookList(storage_, selectedBook_, libraryPageStart_, deviceStatus_.snapshot());
  setCpuFrequencyMhz(40);
  sleepDisplay();
}

void ReaderApp::moveLibrarySelection(int delta) {
  int count = storage_.bookCount();
  if (count <= 0) {
    return;
  }

  int previousSelected = selectedBook_;
  int pageEnd = min(count - 1, libraryPageStart_ + kLibraryPageSize - 1);
  if (delta < 0) {
    if (selectedBook_ > libraryPageStart_) {
      selectedBook_--;
    } else if (libraryPageStart_ > 0) {
      libraryPageStart_ = max(0, libraryPageStart_ - kLibraryPageSize);
      selectedBook_ = min(count - 1, libraryPageStart_ + kLibraryPageSize - 1);
      drawLibrary();
      return;
    } else {
      return;
    }
  } else {
    if (selectedBook_ < pageEnd) {
      selectedBook_++;
    } else if (pageEnd + 1 < count) {
      libraryPageStart_ = pageEnd + 1;
      selectedBook_ = libraryPageStart_;
      drawLibrary();
      return;
    } else {
      return;
    }
  }

  wakeDisplay();
  setCpuFrequencyMhz(80);
  ui_.drawBookListSelection(storage_, selectedBook_, previousSelected, libraryPageStart_);
  setCpuFrequencyMhz(40);
  sleepDisplay();
}

void ReaderApp::openSelectedBook() {
  if (storage_.bookCount() == 0) {
    return;
  }
  activeBook_ = selectedBook_;
  invalidatePageCaches();
  const BookEntry &book = storage_.bookAt(activeBook_);
  storage_.saveLastBookPath(book);
  currentOffset_ = min(storage_.loadOffset(book), book.size);
  nextOffset_ = currentOffset_;
  previousCount_ = 0;
  pageTurns_ = 0;
  rebuildPreviousHistory(book);
  state_ = STATE_READING;
  drawCurrentPage(true);
}

void ReaderApp::drawCurrentPage(bool fullRefresh) {
  wakeDisplay();
  setCpuFrequencyMhz(80);
  if (activeBook_ < 0 || activeBook_ >= storage_.bookCount()) {
    state_ = STATE_LIBRARY;
    drawLibrary();
    return;
  }

  const BookEntry &book = storage_.bookAt(activeBook_);

  M5.Display.setEpdMode(epd_quality);
  M5Canvas canvas(&M5.Display);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.fillSprite(TFT_WHITE);
  canvas.setTextColor(TFT_BLACK, TFT_WHITE);
  canvas.setTextDatum(top_left);
  canvas.setFont(&fonts::FreeSans9pt7b);

  deviceStatus_.refresh();
  ui_.drawReadingShell(canvas, book, currentOffset_, book.size, deviceStatus_.snapshot());
  PageLayout page;
  if (cacheMatches(currentPageCache_, activeBook_, currentOffset_)) {
    page = layout_.renderPage(canvas, currentPageCache_.text);
  } else if (cacheMatches(nextPageCache_, activeBook_, currentOffset_)) {
    currentPageCache_ = nextPageCache_;
    nextPageCache_.valid = false;
    page = layout_.renderPage(canvas, currentPageCache_.text);
  } else if (book.embedded) {
    page = layout_.renderPage(canvas, book.embeddedData, book.size, currentOffset_);
  } else {
    File file = storage_.openBook(book);
    if (!file) {
      canvas.deleteSprite();
      ui_.drawMessage("打开失败", book.path);
      setCpuFrequencyMhz(40);
      sleepDisplay();
      return;
    }
    page = layout_.renderPage(canvas, file, currentOffset_);
    file.close();
  }
  nextOffset_ = page.nextOffset > currentOffset_ ? page.nextOffset : currentOffset_;
  canvas.pushSprite(0, 0);
  canvas.deleteSprite();

  storage_.saveOffset(book, currentOffset_);
  storage_.saveLastBookPath(book);
  if (!cacheMatches(currentPageCache_, activeBook_, currentOffset_)) {
    buildPageCache(currentOffset_, currentPageCache_);
  }
  prefetchNextPage();
  setCpuFrequencyMhz(40);
  sleepDisplay();
}

bool ReaderApp::buildPageCache(uint32_t offset, CachedPage &cache) {
  cache.valid = false;
  if (activeBook_ < 0 || activeBook_ >= storage_.bookCount()) {
    return false;
  }

  const BookEntry &book = storage_.bookAt(activeBook_);
  bool ok = false;
  if (book.embedded) {
    ok = layout_.buildPage(book.embeddedData, book.size, offset, cache.text);
  } else {
    File file = storage_.openBook(book);
    if (!file) {
      return false;
    }
    ok = layout_.buildPage(file, offset, cache.text);
    file.close();
  }
  if (!ok) {
    return false;
  }
  cache.bookIndex = activeBook_;
  cache.offset = offset;
  cache.valid = true;
  return true;
}

bool ReaderApp::cacheMatches(const CachedPage &cache, int bookIndex, uint32_t offset) const {
  return cache.valid && cache.bookIndex == bookIndex && cache.offset == offset;
}

void ReaderApp::invalidatePageCaches() {
  currentPageCache_.valid = false;
  nextPageCache_.valid = false;
}

void ReaderApp::prefetchNextPage() {
  if (nextOffset_ <= currentOffset_) {
    nextPageCache_.valid = false;
    return;
  }
  if (!cacheMatches(nextPageCache_, activeBook_, nextOffset_)) {
    buildPageCache(nextOffset_, nextPageCache_);
  }
}

void ReaderApp::nextPage() {
  if (activeBook_ < 0 || nextOffset_ <= currentOffset_) {
    return;
  }
  rememberPrevious(currentOffset_);
  currentOffset_ = nextOffset_;
  pageTurns_++;
  drawCurrentPage(true);
}

void ReaderApp::previousPage() {
  if (previousCount_ <= 0) {
    if (currentOffset_ > 0) {
      currentOffset_ = 0;
      pageTurns_++;
      drawCurrentPage(true);
    }
    return;
  }
  currentOffset_ = previousOffsets_[--previousCount_];
  pageTurns_++;
  drawCurrentPage(true);
}

void ReaderApp::enterDeepSleep() {
  if (activeBook_ >= 0 && activeBook_ < storage_.bookCount()) {
    const BookEntry &book = storage_.bookAt(activeBook_);
    storage_.saveOffset(book, currentOffset_);
    storage_.saveLastBookPath(book);
  }

  wakeDisplay();
  M5.Display.waitDisplay();
  M5.Display.sleep();
  setCpuFrequencyMhz(80);

  while (digitalRead(buttonBack_.pin) == LOW) {
    delay(10);
  }
  delay(80);

  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_38, 0);
  esp_deep_sleep_start();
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

void ReaderApp::rebuildPreviousHistory(const BookEntry &book) {
  if (currentOffset_ == 0) {
    return;
  }

  uint32_t offset = 0;
  if (book.embedded) {
    while (offset < currentOffset_) {
      PageLayout page = layout_.measurePage(book.embeddedData, book.size, offset);
      if (page.nextOffset <= offset || page.nextOffset > currentOffset_) {
        break;
      }
      rememberPrevious(offset);
      offset = page.nextOffset;
    }
    currentOffset_ = offset;
    return;
  }

  File file = storage_.openBook(book);
  if (!file) {
    currentOffset_ = 0;
    return;
  }
  while (offset < currentOffset_) {
    PageLayout page = layout_.measurePage(file, offset);
    if (page.nextOffset <= offset || page.nextOffset > currentOffset_) {
      break;
    }
    rememberPrevious(offset);
    offset = page.nextOffset;
  }
  file.close();
  currentOffset_ = offset;
}
