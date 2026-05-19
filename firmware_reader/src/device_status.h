#pragma once

#include <Arduino.h>

struct DeviceStatusSnapshot {
  bool hasEnvironment = false;
  bool hasBattery = false;
  float temperatureC = 0.0f;
  float humidity = 0.0f;
  int batteryLevel = -1;
  bool charging = false;
};

class DeviceStatus {
 public:
  void begin();
  void refresh();
  const DeviceStatusSnapshot &snapshot() const;

 private:
  DeviceStatusSnapshot snapshot_;
  bool sht40Present_ = false;
  uint32_t lastRefreshMs_ = 0;

  bool readSht40(float &temperatureC, float &humidity);
  int readBatteryLevel(bool &charging);
};
