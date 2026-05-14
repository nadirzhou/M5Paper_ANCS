#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include "esp_bt.h"
#include "reader_app.h"

ReaderApp app;

void setup() {
  setCpuFrequencyMhz(40);
  btStop();
  esp_bt_controller_disable();
  WiFi.mode(WIFI_OFF);
  WiFi.disconnect(true, true);

  Serial.begin(115200);
  delay(100);

  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.output_power = false;
  cfg.internal_imu = false;
  cfg.internal_mic = false;
  cfg.internal_spk = false;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.setEpdMode(epd_quality);
  M5.setTouchButtonHeight(0);
  if (M5.Display.touch()) {
    M5.Display.touch()->sleep();
  }
  M5.Touch.end();

  app.begin();
}

void loop() {
  app.update();
}
