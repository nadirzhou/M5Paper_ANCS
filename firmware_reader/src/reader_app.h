#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include "book_storage.h"
#include "text_layout.h"
#include "ui.h"

class ReaderApp {
 public:
  void begin();
  void update();

 private:
  struct DirectButton {
    int pin = -1;
    bool stablePressed = false;
    bool lastRawPressed = false;
    bool clicked = false;
    uint32_t rawChangedMs = 0;
  };

  enum State {
    STATE_LIBRARY,
    STATE_READING
  };

  BookStorage storage_;
  TextLayout layout_;
  ReaderUi ui_;
  State state_ = STATE_LIBRARY;
  int selectedBook_ = 0;
  int activeBook_ = -1;
  uint32_t currentOffset_ = 0;
  uint32_t nextOffset_ = 0;
  uint32_t previousOffsets_[64] = {};
  int previousCount_ = 0;
  int pageTurns_ = 0;
  uint32_t lastTouchMs_ = 0;
  DirectButton buttonPrev_{37};
  DirectButton buttonBack_{38};
  DirectButton buttonNext_{39};

  void setupButtons();
  void updateButtons();
  void updateButton(DirectButton &button, uint32_t now);
  void handleButtons();
  void drawLibrary();
  void openSelectedBook();
  void drawCurrentPage(bool fullRefresh);
  void nextPage();
  void previousPage();
  void handleTouch(int x, int y);
  bool readTouch(int &x, int &y);
  void rememberPrevious(uint32_t offset);
};
