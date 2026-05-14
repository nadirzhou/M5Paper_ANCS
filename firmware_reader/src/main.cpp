#include <Arduino.h>
#include <M5Unified.h>
#include "reader_app.h"

ReaderApp app;

void setup() {
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  delay(100);

  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.setEpdMode(epd_quality);
  M5.setTouchButtonHeight(0);

  app.begin();
}

void loop() {
  app.update();
}

