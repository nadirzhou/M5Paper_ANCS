#include "device_status.h"

#include <M5Unified.h>

namespace {
constexpr uint8_t kSht30Address = 0x44;
constexpr uint32_t kI2cFreq = 100000;

uint8_t crc8(const uint8_t *data, size_t length) {
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : (crc << 1);
    }
  }
  return crc;
}
}

void DeviceStatus::begin() {
  sht40Present_ = M5.In_I2C.scanID(kSht30Address, kI2cFreq);
  refresh();
}

void DeviceStatus::refresh() {
  uint32_t now = millis();
  if (lastRefreshMs_ && now - lastRefreshMs_ < 5000) {
    return;
  }
  lastRefreshMs_ = now;

  float temperatureC = 0.0f;
  float humidity = 0.0f;
  snapshot_.hasEnvironment = sht40Present_ && readSht40(temperatureC, humidity);
  if (snapshot_.hasEnvironment) {
    snapshot_.temperatureC = temperatureC;
    snapshot_.humidity = humidity;
  }

  bool charging = false;
  int batteryLevel = readBatteryLevel(charging);
  snapshot_.hasBattery = batteryLevel >= 0;
  snapshot_.batteryLevel = batteryLevel;
  snapshot_.charging = charging;
}

const DeviceStatusSnapshot &DeviceStatus::snapshot() const {
  return snapshot_;
}

bool DeviceStatus::readSht40(float &temperatureC, float &humidity) {
  uint8_t command[] = {0x2C, 0x06};
  if (!M5.In_I2C.start(kSht30Address, false, kI2cFreq)) return false;
  bool ok = M5.In_I2C.write(command, sizeof(command));
  ok = M5.In_I2C.stop() && ok;
  if (!ok) return false;

  delay(20);
  uint8_t data[6] = {};
  if (!M5.In_I2C.start(kSht30Address, true, kI2cFreq)) return false;
  ok = M5.In_I2C.read(data, sizeof(data), true);
  ok = M5.In_I2C.stop() && ok;
  if (!ok) return false;

  if (crc8(data, 2) != data[2] || crc8(data + 3, 2) != data[5]) {
    return false;
  }

  uint16_t rawT = (static_cast<uint16_t>(data[0]) << 8) | data[1];
  uint16_t rawH = (static_cast<uint16_t>(data[3]) << 8) | data[4];
  temperatureC = -45.0f + 175.0f * static_cast<float>(rawT) / 65535.0f;
  humidity = 100.0f * static_cast<float>(rawH) / 65535.0f;
  humidity = constrain(humidity, 0.0f, 100.0f);
  return true;
}

int DeviceStatus::readBatteryLevel(bool &charging) {
  auto chargeState = M5.Power.isCharging();
  charging = chargeState == m5::Power_Class::is_charging;

  int level = M5.Power.getBatteryLevel();
  if (level >= 0 && level <= 100) {
    return level;
  }

  int voltage = M5.Power.getBatteryVoltage();
  if (voltage <= 0) {
    return -1;
  }
  level = map(constrain(voltage, 3300, 4200), 3300, 4200, 0, 100);
  return constrain(level, 0, 100);
}
