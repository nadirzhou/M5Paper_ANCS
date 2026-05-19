#pragma once

#include <Arduino.h>
#include <M5Unified.h>
#include "book_storage.h"
#include "serial_maintenance.h"
#include "text_layout.h"
#include "ui.h"

class ReaderApp {
 public:
  void begin();
  void update();

 private:
  static constexpr uint32_t kMaintenanceWindowMs = 0;
  static constexpr uint32_t kMaintenanceSessionMs = 600000;
  static constexpr int kLibraryPageSize = 12;

  struct DirectButton {
    int pin = -1;
    bool stablePressed = false;
    bool lastRawPressed = false;
    bool clicked = false;
    bool longClicked = false;
    bool longHandled = false;
    uint32_t rawChangedMs = 0;
    uint32_t pressedSinceMs = 0;
  };

  enum State {
    STATE_LIBRARY,
    STATE_READING
  };

  struct CachedPage {
    bool valid = false;
    int bookIndex = -1;
    uint32_t offset = 0;
    PageText text;
  };

  BookStorage storage_;
  DeviceStatus deviceStatus_;
  SerialMaintenance serial_;
  TextLayout layout_;
  ReaderUi ui_;
  State state_ = STATE_LIBRARY;
  int selectedBook_ = 0;
  int libraryPageStart_ = 0;
  int activeBook_ = -1;
  uint32_t currentOffset_ = 0;
  uint32_t nextOffset_ = 0;
  uint32_t previousOffsets_[64] = {};
  int previousCount_ = 0;
  int pageTurns_ = 0;
  DirectButton buttonPrev_{37};
  DirectButton buttonBack_{38};
  DirectButton buttonNext_{39};
  uint32_t maintenanceUntilMs_ = 0;
  uint32_t keepAwakeUntilMs_ = 0;
  CachedPage currentPageCache_;
  CachedPage nextPageCache_;

  void setupButtons();
  void updateButtons();
  void updateButton(DirectButton &button, uint32_t now);
  void handleButtons();
  bool restoreAfterDeepSleep();
  bool maintenanceActive() const;
  void keepAwake(uint32_t durationMs = 180);
  void idleSleep();
  void markWakeClick(DirectButton &button);
  void wakeDisplay();
  void sleepDisplay();
  void drawLibrary();
  void moveLibrarySelection(int delta);
  void openSelectedBook();
  void drawCurrentPage(bool fullRefresh);
  bool buildPageCache(uint32_t offset, CachedPage &cache);
  bool cacheMatches(const CachedPage &cache, int bookIndex, uint32_t offset) const;
  void invalidatePageCaches();
  void prefetchNextPage();
  void nextPage();
  void previousPage();
  void enterDeepSleep();
  void rememberPrevious(uint32_t offset);
  void rebuildPreviousHistory(const BookEntry &book);
};
