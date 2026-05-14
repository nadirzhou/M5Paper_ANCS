#include <Arduino.h>
#include <M5Unified.h>
#include "esp_bt.h"
#include "esp_wifi.h"
#include "reader_app.h"

ReaderApp app;

void setup() {
  setCpuFrequencyMhz(40);
  btStop();
  esp_bt_controller_disable();
  esp_wifi_stop();
  esp_wifi_deinit();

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
