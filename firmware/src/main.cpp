#include <Arduino.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLEDevice.h>
#include <BLERemoteDescriptor.h>
#include <BLERemoteCharacteristic.h>
#include <BLESecurity.h>
#include <M5GFX.h>
#include <M5Unified.h>
#include <esp_log.h>
#include <esp_pm.h>
#include <vector>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

// Apple Notification Center Service.
// Apple docs: service 7905F431-B5CE-4E99-A40F-4B1E122D00D0;
// Notification Source, Control Point, and Data Source characteristics.
static BLEUUID ANCS_SERVICE_UUID("7905F431-B5CE-4E99-A40F-4B1E122D00D0");
static BLEUUID NOTIFICATION_SOURCE_UUID("9FBF120D-6301-42D9-8C58-25E699A21DBD");
static BLEUUID CONTROL_POINT_UUID("69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9");
static BLEUUID DATA_SOURCE_UUID("22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB");

enum BleState {
  BLE_IDLE,
  BLE_SCANNING,
  BLE_CONNECTING,
  BLE_DISCOVERING,
  BLE_AUTHORIZING,
  BLE_SUBSCRIBED,
  BLE_DISCONNECTED,
  BLE_ERROR
};

struct LocalSensors {
  float temp = NAN;
  float humidity = NAN;
  int battery = -1;
  float voltage = NAN;
};

struct AncsEvent {
  uint8_t eventId = 0;
  uint8_t eventFlags = 0;
  uint8_t categoryId = 0;
  uint8_t categoryCount = 0;
  uint32_t uid = 0;
};

struct NotificationItem {
  bool valid = false;
  uint32_t uid = 0;
  uint8_t categoryId = 0;
  uint8_t flags = 0;
  String appId = "";
  String title = "Waiting for iPhone notifications";
  String subtitle = "";
  String message = "Open iPhone Bluetooth settings if pairing prompt does not appear.";
  String date = "";
};

struct DirectButton {
  int pin = -1;
  bool stablePressed = false;
  bool lastRawPressed = false;
  bool clicked = false;
  uint32_t rawChangedMs = 0;
};

constexpr int SCREEN_W = 540;
constexpr int SCREEN_H = 960;
constexpr int STATUS_Y = 902;
constexpr int MAX_NOTIFICATIONS = 8;
constexpr int MAX_DETAIL_QUEUE = 8;
constexpr int EXPECTED_NOTIFICATION_ATTRS = 5;
constexpr int NOTIFICATION_LIST_TOP = 104;
constexpr int NOTIFICATION_LIST_BOTTOM = 790;
constexpr int NOTIFICATION_ROW_H = 154;
constexpr bool DEBUG_LOG = false;
constexpr uint32_t SCAN_BACKOFF_INITIAL_MS = 3000;
constexpr uint32_t SCAN_BACKOFF_MAX_MS = 15000;
constexpr uint32_t REDRAW_IDLE_INTERVAL_MS = 1200;
constexpr uint32_t REDRAW_BURST_INTERVAL_MS = 5000;
constexpr uint32_t LOOP_DELAY_ACTIVE_MS = 80;
constexpr uint32_t LOOP_DELAY_IDLE_CONNECTED_MS = 220;
constexpr uint32_t LOOP_DELAY_IDLE_DISCONNECTED_MS = 500;
constexpr uint32_t M5_MAINTENANCE_UPDATE_MS = 10000;
constexpr uint32_t DIRECT_BUTTON_DEBOUNCE_MS = 60;
constexpr int BUTTON_A_PIN = 37;
constexpr int BUTTON_B_PIN = 38;
constexpr int BUTTON_C_PIN = 39;

const char *BLOCKED_APP_IDS[] = {
  "com.taobao.taobao4iphone",
  "com.360buy.jdmobile",
  "com.apple.Fitness",
  "com.apple.findmy"
};

BleState bleState = BLE_IDLE;
LocalSensors sensors;
NotificationItem notifications[MAX_NOTIFICATIONS];
int notificationCount = 0;
int notificationScroll = 0;
DirectButton buttonA{BUTTON_A_PIN};
DirectButton buttonB{BUTTON_B_PIN};
DirectButton buttonC{BUTTON_C_PIN};

BLEAdvertisedDevice *candidateDevice = nullptr;
BLEAdvertisedDevice *bestAppleDevice = nullptr;
int bestAppleRssi = -127;
BLEClient *bleClient = nullptr;
BLERemoteCharacteristic *notificationSource = nullptr;
BLERemoteCharacteristic *controlPoint = nullptr;
BLERemoteCharacteristic *dataSource = nullptr;

bool doConnect = false;
bool redrawRequested = true;
bool scanRequested = true;
bool bleAuthOk = false;
int scanSeenCount = 0;
String lastScanDevice = "";
uint32_t notificationEventCount = 0;
uint32_t dataPacketCount = 0;
uint32_t pendingDetailUid = 0;
bool hasPendingDetail = false;
uint32_t detailQueue[MAX_DETAIL_QUEUE] = {};
int detailQueueCount = 0;
unsigned long lastDetailRequestMs = 0;
unsigned long pendingDetailSinceMs = 0;
std::vector<uint8_t> dataBuffer;

unsigned long lastScanMs = 0;
unsigned long nextScanAllowedMs = 0;
uint32_t scanBackoffMs = SCAN_BACKOFF_INITIAL_MS;
unsigned long lastSensorMs = 0;
unsigned long lastHeartbeatMs = 0;
unsigned long lastDrawMs = 0;
unsigned long ignoreInputUntil = 0;
unsigned long lastM5MaintenanceMs = 0;
String statusLine = "Booting";
String lastBleError = "";
String lastTriedAddress = "";

String f1(float value) {
  return isnan(value) ? "--" : String(value, 1);
}

void inputCooldown(uint32_t ms = 320) {
  ignoreInputUntil = millis() + ms;
}

bool inputLocked() {
  return static_cast<int32_t>(millis() - ignoreInputUntil) < 0;
}

bool timeReached(unsigned long timestamp) {
  return static_cast<int32_t>(millis() - timestamp) >= 0;
}

void resetScanBackoff() {
  scanBackoffMs = SCAN_BACKOFF_INITIAL_MS;
  nextScanAllowedMs = 0;
}

void scheduleScanBackoff() {
  nextScanAllowedMs = millis() + scanBackoffMs;
  scanBackoffMs = min(scanBackoffMs * 3, SCAN_BACKOFF_MAX_MS);
}

uint32_t redrawIntervalMs() {
  return (hasPendingDetail || detailQueueCount > 0 || bleState == BLE_SCANNING || bleState == BLE_CONNECTING ||
          bleState == BLE_DISCOVERING || bleState == BLE_AUTHORIZING)
             ? REDRAW_BURST_INTERVAL_MS
             : REDRAW_IDLE_INTERVAL_MS;
}

uint32_t loopDelayMs() {
  if (doConnect || hasPendingDetail || detailQueueCount > 0 || bleState == BLE_SCANNING ||
      bleState == BLE_CONNECTING || bleState == BLE_DISCOVERING || bleState == BLE_AUTHORIZING) {
    return LOOP_DELAY_ACTIVE_MS;
  }
  return bleState == BLE_SUBSCRIBED ? LOOP_DELAY_IDLE_CONNECTED_MS : LOOP_DELAY_IDLE_DISCONNECTED_MS;
}

void setupPowerManagement() {
  setCpuFrequencyMhz(80);
#if CONFIG_PM_ENABLE
  esp_pm_config_esp32_t pmConfig = {};
  pmConfig.max_freq_mhz = 80;
  pmConfig.min_freq_mhz = 10;
  pmConfig.light_sleep_enable = true;
  esp_err_t err = esp_pm_configure(&pmConfig);
  if (DEBUG_LOG) Serial.printf("pm configure err=%d\n", err);
#endif
}

void setupTouchDisabled() {
  if (M5.Display.touch()) M5.Display.touch()->sleep();
  M5.Touch.end();
}

void setupDirectButtons() {
  pinMode(BUTTON_A_PIN, INPUT);
  pinMode(BUTTON_B_PIN, INPUT);
  pinMode(BUTTON_C_PIN, INPUT);
  buttonA.stablePressed = buttonA.lastRawPressed = digitalRead(BUTTON_A_PIN) == LOW;
  buttonB.stablePressed = buttonB.lastRawPressed = digitalRead(BUTTON_B_PIN) == LOW;
  buttonC.stablePressed = buttonC.lastRawPressed = digitalRead(BUTTON_C_PIN) == LOW;
  uint32_t now = millis();
  buttonA.rawChangedMs = now;
  buttonB.rawChangedMs = now;
  buttonC.rawChangedMs = now;
}

void updateDirectButton(DirectButton &button, uint32_t now) {
  bool rawPressed = digitalRead(button.pin) == LOW;
  button.clicked = false;
  if (rawPressed != button.lastRawPressed) {
    button.lastRawPressed = rawPressed;
    button.rawChangedMs = now;
    return;
  }
  if (rawPressed != button.stablePressed && now - button.rawChangedMs >= DIRECT_BUTTON_DEBOUNCE_MS) {
    bool wasPressed = button.stablePressed;
    button.stablePressed = rawPressed;
    button.clicked = wasPressed && !button.stablePressed;
  }
}

void updateDirectButtons() {
  uint32_t now = millis();
  updateDirectButton(buttonA, now);
  updateDirectButton(buttonB, now);
  updateDirectButton(buttonC, now);
}

void runM5MaintenanceUpdate() {
  if (millis() - lastM5MaintenanceMs < M5_MAINTENANCE_UPDATE_MS) return;
  lastM5MaintenanceMs = millis();
  M5.update();
}

String bleStateName() {
  switch (bleState) {
    case BLE_IDLE: return "Idle";
    case BLE_SCANNING: return "Scanning";
    case BLE_CONNECTING: return "Connecting";
    case BLE_DISCOVERING: return "Discovering";
    case BLE_AUTHORIZING: return "Authorizing";
    case BLE_SUBSCRIBED: return "Connected";
    case BLE_DISCONNECTED: return "Disconnected";
    case BLE_ERROR: return "Error";
  }
  return "Unknown";
}

String categoryName(uint8_t id) {
  switch (id) {
    case 1: return "Call";
    case 2: return "Missed";
    case 3: return "Voicemail";
    case 4: return "Social";
    case 5: return "Schedule";
    case 6: return "Email";
    case 7: return "News";
    case 8: return "Health";
    case 9: return "Finance";
    case 10: return "Location";
    case 11: return "Media";
    default: return "Other";
  }
}

int utf8CharBytes(const String &text, int index) {
  uint8_t ch = static_cast<uint8_t>(text[index]);
  if (ch < 0x80) return 1;
  if ((ch & 0xE0) == 0xC0) return 2;
  if ((ch & 0xF0) == 0xE0) return 3;
  if ((ch & 0xF8) == 0xF0) return 4;
  return 1;
}

bool isAsciiTokenChar(char ch) {
  return (ch >= '0' && ch <= '9') ||
         (ch >= 'A' && ch <= 'Z') ||
         (ch >= 'a' && ch <= 'z') ||
         ch == '_' || ch == '-' || ch == '.' || ch == '/' || ch == ':' ||
         ch == '@' || ch == '#' || ch == '&' || ch == '?' || ch == '=';
}

int wrapped(M5Canvas &c, const String &text, int x, int y, int width, int lineH, int bottom) {
  String line;
  auto emit = [&]() {
    if (!line.length()) return true;
    if (y + lineH > bottom) return false;
    c.drawString(line, x, y);
    y += lineH;
    line = "";
    return true;
  };

  int i = 0;
  while (i < text.length()) {
    char ch = text[i];
    if (ch == '\r' || ch == '\t') {
      i++;
      continue;
    }
    if (ch == '\n') {
      if (!emit()) return y;
      i++;
      continue;
    }
    if (ch == ' ') {
      if (line.length() && c.textWidth(line + " ") <= width) line += " ";
      i++;
      continue;
    }

    String token;
    if (static_cast<uint8_t>(ch) < 0x80 && isAsciiTokenChar(ch)) {
      while (i < text.length() &&
             static_cast<uint8_t>(text[i]) < 0x80 &&
             isAsciiTokenChar(text[i])) {
        token += text[i++];
      }
    } else {
      int bytes = utf8CharBytes(text, i);
      token = text.substring(i, min(i + bytes, static_cast<int>(text.length())));
      i += bytes;
    }

    String candidate = line + token;
    if (!line.length() || c.textWidth(candidate) <= width) {
      line = candidate;
      continue;
    }

    if (!emit()) return y;
    line = token;

    if (c.textWidth(line) > width) {
      String clipped;
      for (int j = 0; j < token.length();) {
        int bytes = utf8CharBytes(token, j);
        String glyph = token.substring(j, min(j + bytes, static_cast<int>(token.length())));
        if (c.textWidth(clipped + glyph + "...") > width) break;
        clipped += glyph;
        j += bytes;
      }
      line = clipped + "...";
    }
  }
  emit();
  return y;
}

bool readSht30(float &temperature, float &humidity) {
  uint8_t cmd[] = {0x2C, 0x06};
  if (!M5.In_I2C.start(0x44, false, 400000)) return false;
  if (!M5.In_I2C.write(cmd, sizeof(cmd))) {
    M5.In_I2C.stop();
    return false;
  }
  M5.In_I2C.stop();
  delay(20);

  uint8_t buf[6] = {};
  if (!M5.In_I2C.start(0x44, true, 400000)) return false;
  bool ok = M5.In_I2C.read(buf, sizeof(buf), true);
  M5.In_I2C.stop();
  if (!ok) return false;

  uint16_t rawT = (buf[0] << 8) | buf[1];
  uint16_t rawH = (buf[3] << 8) | buf[4];
  temperature = -45.0f + 175.0f * rawT / 65535.0f;
  humidity = 100.0f * rawH / 65535.0f;
  return true;
}

void updateSensors(bool force = false) {
  if (!force && millis() - lastSensorMs < 60000) return;
  lastSensorMs = millis();
  readSht30(sensors.temp, sensors.humidity);
  sensors.battery = M5.Power.getBatteryLevel();
  sensors.voltage = M5.Power.getBatteryVoltage() / 1000.0f;
}

void putNotificationFirst(const NotificationItem &item) {
  int existing = -1;
  for (int i = 0; i < notificationCount; ++i) {
    if (notifications[i].valid && notifications[i].uid == item.uid) {
      existing = i;
      break;
    }
  }

  if (existing >= 0) {
    for (int i = existing; i > 0; --i) notifications[i] = notifications[i - 1];
    notifications[0] = item;
  } else {
    int limit = notificationCount < MAX_NOTIFICATIONS ? notificationCount : MAX_NOTIFICATIONS - 1;
    for (int i = limit; i > 0; --i) notifications[i] = notifications[i - 1];
    notifications[0] = item;
    if (notificationCount < MAX_NOTIFICATIONS) notificationCount++;
  }
  notificationScroll = 0;
}

void removeNotification(uint32_t uid) {
  for (int i = 0; i < notificationCount; ++i) {
    if (notifications[i].valid && notifications[i].uid == uid) {
      for (int j = i; j < notificationCount - 1; ++j) notifications[j] = notifications[j + 1];
      notificationCount--;
      int maxScroll = max(0, notificationCount - 1);
      if (notificationScroll > maxScroll) notificationScroll = maxScroll;
      redrawRequested = true;
      return;
    }
  }
}

bool isBlockedAppId(const String &appId) {
  for (const char *blocked : BLOCKED_APP_IDS) {
    if (appId == blocked) return true;
  }
  return false;
}

NotificationItem *findOrCreateNotification(uint32_t uid) {
  for (int i = 0; i < notificationCount; ++i) {
    if (notifications[i].valid && notifications[i].uid == uid) return &notifications[i];
  }

  NotificationItem item;
  item.valid = true;
  item.uid = uid;
  item.title = "Notification " + String(uid);
  item.message = "Waiting for details from iPhone...";
  putNotificationFirst(item);
  return &notifications[0];
}

bool detailQueued(uint32_t uid) {
  if (hasPendingDetail && pendingDetailUid == uid) return true;
  for (int i = 0; i < detailQueueCount; ++i) {
    if (detailQueue[i] == uid) return true;
  }
  return false;
}

void queueNotificationAttributes(uint32_t uid) {
  if (detailQueued(uid)) return;
  int limit = detailQueueCount < MAX_DETAIL_QUEUE ? detailQueueCount : MAX_DETAIL_QUEUE - 1;
  for (int i = limit; i > 0; --i) detailQueue[i] = detailQueue[i - 1];
  detailQueue[0] = uid;
  if (detailQueueCount < MAX_DETAIL_QUEUE) {
    detailQueueCount++;
    if (DEBUG_LOG) Serial.printf("queued attributes uid=%lu queue=%d\n", static_cast<unsigned long>(uid), detailQueueCount);
  } else {
    if (DEBUG_LOG) Serial.printf("queued latest attributes uid=%lu queue full, dropped oldest\n", static_cast<unsigned long>(uid));
  }
}

void requestNotificationAttributes(uint32_t uid) {
  if (!controlPoint || (!controlPoint->canWrite() && !controlPoint->canWriteNoResponse())) {
    if (DEBUG_LOG) Serial.println("control point not writable");
    return;
  }
  uint8_t cmd[32];
  size_t i = 0;
  cmd[i++] = 0;  // CommandIDGetNotificationAttributes
  cmd[i++] = uid & 0xFF;
  cmd[i++] = (uid >> 8) & 0xFF;
  cmd[i++] = (uid >> 16) & 0xFF;
  cmd[i++] = (uid >> 24) & 0xFF;
  cmd[i++] = 0;  // AppIdentifier, no max length parameter
  cmd[i++] = 1;  // Title
  cmd[i++] = 96;
  cmd[i++] = 0;
  cmd[i++] = 2;  // Subtitle
  cmd[i++] = 80;
  cmd[i++] = 0;
  cmd[i++] = 3;  // Message
  cmd[i++] = 240;
  cmd[i++] = 0;
  cmd[i++] = 5;  // Date

  pendingDetailUid = uid;
  hasPendingDetail = true;
  pendingDetailSinceMs = millis();
  dataBuffer.clear();
  bool withResponse = controlPoint->canWrite();
  bool ok = controlPoint->writeValue(cmd, i, withResponse);
  if (DEBUG_LOG) Serial.printf("request attributes uid=%lu ok=%d\n", static_cast<unsigned long>(uid), ok);
  if (!ok) {
    pendingDetailUid = 0;
    hasPendingDetail = false;
    pendingDetailSinceMs = 0;
  }
}

void parseDataBuffer() {
  if (dataBuffer.size() < 5) return;
  if (dataBuffer[0] != 0) {
    if (DEBUG_LOG) {
      Serial.printf("data source unexpected command=%u len=%u\n",
                    dataBuffer[0],
                    static_cast<unsigned int>(dataBuffer.size()));
    }
    dataBuffer.clear();
    return;
  }

  uint32_t uid = dataBuffer[1] | (dataBuffer[2] << 8) | (dataBuffer[3] << 16) | (dataBuffer[4] << 24);
  NotificationItem *item = findOrCreateNotification(uid);
  size_t offset = 5;
  int parsedAttrs = 0;

  while (offset + 3 <= dataBuffer.size()) {
    uint8_t attr = dataBuffer[offset++];
    uint16_t len = dataBuffer[offset] | (dataBuffer[offset + 1] << 8);
    offset += 2;
    if (offset + len > dataBuffer.size()) return;

    String value;
    for (uint16_t i = 0; i < len; ++i) value += static_cast<char>(dataBuffer[offset + i]);
    offset += len;
    parsedAttrs++;

    switch (attr) {
      case 0: item->appId = value; break;
      case 1: item->title = value.length() ? value : "(no title)"; break;
      case 2: item->subtitle = value; break;
      case 3: item->message = value; break;
      case 5: item->date = value; break;
      default: break;
    }
  }

  if (parsedAttrs >= EXPECTED_NOTIFICATION_ATTRS || offset == dataBuffer.size()) {
    if (DEBUG_LOG) {
      Serial.printf("details uid=%lu app=%s title=%s message=%s\n",
                    static_cast<unsigned long>(uid),
                    item->appId.c_str(),
                    item->title.c_str(),
                    item->message.c_str());
    }
    if (isBlockedAppId(item->appId)) {
      if (DEBUG_LOG) {
        Serial.printf("blocked notification uid=%lu app=%s\n",
                      static_cast<unsigned long>(uid),
                      item->appId.c_str());
      }
      removeNotification(uid);
    }
    dataBuffer.clear();
    pendingDetailUid = 0;
    hasPendingDetail = false;
    pendingDetailSinceMs = 0;
    redrawRequested = true;
  }
}

void onDataSource(BLERemoteCharacteristic *, uint8_t *payload, size_t length, bool) {
  dataPacketCount++;
  if (DEBUG_LOG) Serial.printf("ancs data packet #%lu len=%u\n", static_cast<unsigned long>(dataPacketCount), static_cast<unsigned int>(length));
  dataBuffer.insert(dataBuffer.end(), payload, payload + length);
  parseDataBuffer();
}

void onNotificationSource(BLERemoteCharacteristic *, uint8_t *payload, size_t length, bool) {
  if (length < 8) {
    if (DEBUG_LOG) Serial.printf("ancs short notification len=%u\n", static_cast<unsigned int>(length));
    return;
  }
  notificationEventCount++;
  AncsEvent ev;
  ev.eventId = payload[0];
  ev.eventFlags = payload[1];
  ev.categoryId = payload[2];
  ev.categoryCount = payload[3];
  ev.uid = payload[4] | (payload[5] << 8) | (payload[6] << 16) | (payload[7] << 24);

  if (DEBUG_LOG) {
    Serial.printf("ancs event #%lu event=%u flags=0x%02x cat=%u count=%u uid=%lu\n",
                  static_cast<unsigned long>(notificationEventCount),
                  ev.eventId, ev.eventFlags, ev.categoryId, ev.categoryCount,
                  static_cast<unsigned long>(ev.uid));
  }

  if (ev.eventId == 2) {
    removeNotification(ev.uid);
    return;
  }

  NotificationItem *item = findOrCreateNotification(ev.uid);
  item->categoryId = ev.categoryId;
  item->flags = ev.eventFlags;
  item->message = "Queued for details from iPhone...";
  redrawRequested = true;
  queueNotificationAttributes(ev.uid);
}

bool enableNotify(BLERemoteCharacteristic *characteristic, notify_callback callback, const char *label) {
  if (!characteristic || !characteristic->canNotify()) {
    if (DEBUG_LOG) Serial.printf("%s cannot notify\n", label);
    return false;
  }

  characteristic->registerForNotify(callback);

  BLERemoteDescriptor *cccd = characteristic->getDescriptor(BLEUUID((uint16_t)0x2902));
  if (!cccd) {
    if (DEBUG_LOG) Serial.printf("%s subscribed; CCCD missing\n", label);
    return true;
  }

  uint8_t notifyOn[] = {0x01, 0x00};
  bool ok = cccd->writeValue(notifyOn, sizeof(notifyOn), true);
  if (DEBUG_LOG) Serial.printf("%s subscribed; CCCD write=%d\n", label, ok);
  return ok;
}

class ClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient *) override {
    statusLine = "BLE connected";
    if (DEBUG_LOG) Serial.println("BLE connected");
  }

  void onDisconnect(BLEClient *) override {
    bleState = BLE_DISCONNECTED;
    statusLine = "BLE disconnected";
    lastBleError = hasPendingDetail ? "Disconnected while fetching details" : "";
    notificationSource = nullptr;
    controlPoint = nullptr;
    dataSource = nullptr;
    pendingDetailUid = 0;
    hasPendingDetail = false;
    pendingDetailSinceMs = 0;
    detailQueueCount = 0;
    dataBuffer.clear();
    doConnect = false;
    scanRequested = true;
    redrawRequested = true;
    scheduleScanBackoff();
    if (DEBUG_LOG) Serial.println("BLE disconnected");
  }
};

class SecurityCallbacks : public BLESecurityCallbacks {
  bool onSecurityRequest() override {
    if (DEBUG_LOG) Serial.println("BLE security request accepted");
    return true;
  }

  uint32_t onPassKeyRequest() override {
    if (DEBUG_LOG) Serial.println("BLE passkey requested");
    return 0;
  }

  void onPassKeyNotify(uint32_t passkey) override {
    statusLine = "Pair code " + String(passkey);
    redrawRequested = true;
    if (DEBUG_LOG) Serial.printf("BLE passkey notify %lu\n", static_cast<unsigned long>(passkey));
  }

  bool onConfirmPIN(uint32_t pin) override {
    statusLine = "Confirm code " + String(pin);
    redrawRequested = true;
    if (DEBUG_LOG) Serial.printf("BLE confirm pin %lu\n", static_cast<unsigned long>(pin));
    return true;
  }

#if defined(CONFIG_BLUEDROID_ENABLED)
  void onAuthenticationComplete(esp_ble_auth_cmpl_t auth) override {
    bleAuthOk = auth.success;
    statusLine = auth.success ? "BLE paired" : "BLE auth failed";
    if (!auth.success && bleClient && bleClient->isConnected()) {
      bleClient->disconnect();
      bleState = BLE_ERROR;
    }
    redrawRequested = true;
    if (DEBUG_LOG) Serial.printf("BLE auth complete success=%d\n", auth.success);
  }
#endif

#if defined(CONFIG_NIMBLE_ENABLED)
  void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
    bleAuthOk = desc && desc->sec_state.encrypted;
    statusLine = bleAuthOk ? "BLE paired" : "BLE auth complete";
    redrawRequested = true;
    if (DEBUG_LOG) Serial.println("BLE auth complete");
  }
#endif
};

class AdvertisedCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertisedDevice) override {
    scanSeenCount++;
    String name = advertisedDevice.haveName() ? advertisedDevice.getName().c_str() : "";
    bool hasAncs = advertisedDevice.haveServiceUUID() && advertisedDevice.isAdvertisingService(ANCS_SERVICE_UUID);
    bool likelyIPhone = name.indexOf("iPhone") >= 0;
    String mfr = advertisedDevice.haveManufacturerData() ? advertisedDevice.getManufacturerData() : "";
    bool appleMfr = mfr.length() >= 2 && static_cast<uint8_t>(mfr[0]) == 0x4C && static_cast<uint8_t>(mfr[1]) == 0x00;
    bool connectableApple = appleMfr && advertisedDevice.isConnectable();
    if (DEBUG_LOG && (scanSeenCount <= 20 || hasAncs || likelyIPhone)) {
      Serial.printf("adv[%d] rssi=%d conn=%d apple=%d name=%s service=%s raw=%s\n",
                    scanSeenCount,
                    advertisedDevice.getRSSI(),
                    advertisedDevice.isConnectable(),
                    appleMfr,
                    name.length() ? name.c_str() : "-",
                    advertisedDevice.haveServiceUUID() ? advertisedDevice.getServiceUUID().toString().c_str() : "-",
                    advertisedDevice.toString().c_str());
      lastScanDevice = name.length() ? name : advertisedDevice.getAddress().toString().c_str();
      statusLine = "Saw " + String(scanSeenCount) + " BLE devices";
      if (scanSeenCount == 1 || hasAncs || likelyIPhone) redrawRequested = true;
    }

    if (hasAncs || likelyIPhone) {
      BLEDevice::getScan()->stop();
      if (candidateDevice) delete candidateDevice;
      candidateDevice = new BLEAdvertisedDevice(advertisedDevice);
      doConnect = true;
      scanRequested = false;
      statusLine = hasAncs ? "ANCS found" : "iPhone candidate";
      redrawRequested = true;
      return;
    }

    if (connectableApple && advertisedDevice.getRSSI() > bestAppleRssi &&
        advertisedDevice.getAddress().toString() != lastTriedAddress) {
      if (bestAppleDevice) delete bestAppleDevice;
      bestAppleDevice = new BLEAdvertisedDevice(advertisedDevice);
      bestAppleRssi = advertisedDevice.getRSSI();
      if (DEBUG_LOG) {
        Serial.print("best apple candidate ");
        Serial.println(bestAppleDevice->toString().c_str());
      }
    }
  }
};

void setupBle() {
  BLEDevice::init("M5Paper ANCS");
  BLEDevice::setMTU(185);

  BLESecurity *security = new BLESecurity();
  security->setAuthenticationMode(true, false, true);
  security->setCapability(ESP_IO_CAP_NONE);
  security->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  security->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
#if defined(CONFIG_BLUEDROID_ENABLED)
  security->setEncryptionLevel(ESP_BLE_SEC_ENCRYPT);
#endif
  BLEDevice::setSecurityCallbacks(new SecurityCallbacks());

  BLEScan *scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(new AdvertisedCallbacks(), true);
  scan->setInterval(320);
  scan->setWindow(160);
  scan->setActiveScan(true);
}

void startScan() {
  if (bleState == BLE_SUBSCRIBED || bleState == BLE_CONNECTING || bleState == BLE_DISCOVERING) return;
  if (!timeReached(nextScanAllowedMs)) return;
  lastScanMs = millis();
  bleState = BLE_SCANNING;
  scanSeenCount = 0;
  bestAppleRssi = -127;
  if (bestAppleDevice) {
    delete bestAppleDevice;
    bestAppleDevice = nullptr;
  }
  lastScanDevice = "";
  statusLine = "Scanning for iPhone ANCS";
  redrawRequested = true;
  if (DEBUG_LOG) Serial.println("BLE scan start");
  BLEDevice::getScan()->start(6, false);
  BLEDevice::getScan()->clearResults();
  if (!doConnect && bestAppleDevice) {
    if (candidateDevice) delete candidateDevice;
    candidateDevice = bestAppleDevice;
    bestAppleDevice = nullptr;
    doConnect = true;
    scanRequested = false;
    statusLine = "Trying Apple BLE device";
    redrawRequested = true;
    return;
  }
  if (!doConnect && bleState == BLE_SCANNING) {
    bleState = BLE_IDLE;
    statusLine = "No ANCS device found; saw " + String(scanSeenCount);
    scanRequested = true;
    scheduleScanBackoff();
    redrawRequested = true;
  }
}

bool connectAncs() {
  if (!candidateDevice) return false;
  bleState = BLE_CONNECTING;
  bleAuthOk = false;
  statusLine = "Connecting to iPhone";
  redrawRequested = true;
  if (DEBUG_LOG) {
    Serial.print("connect ");
    Serial.println(candidateDevice->toString().c_str());
  }
  lastTriedAddress = candidateDevice->getAddress().toString();

  if (bleClient) {
    delete bleClient;
    bleClient = nullptr;
  }

  bleClient = BLEDevice::createClient();
  bleClient->setClientCallbacks(new ClientCallbacks());
  if (!bleClient->connect(candidateDevice)) {
    lastBleError = "connect failed";
    bleState = BLE_ERROR;
    scheduleScanBackoff();
    return false;
  }
  bleClient->setMTU(185);

  bleState = BLE_DISCOVERING;
  BLERemoteService *service = bleClient->getService(ANCS_SERVICE_UUID);
  if (!service) {
    lastBleError = "ANCS service missing";
    statusLine = "Not an ANCS iPhone";
    bleClient->disconnect();
    bleState = BLE_ERROR;
    return false;
  }
  if (DEBUG_LOG) Serial.println("ANCS service found");

  notificationSource = service->getCharacteristic(NOTIFICATION_SOURCE_UUID);
  controlPoint = service->getCharacteristic(CONTROL_POINT_UUID);
  dataSource = service->getCharacteristic(DATA_SOURCE_UUID);
  if (!notificationSource || !controlPoint || !dataSource) {
    lastBleError = "ANCS chars missing";
    bleClient->disconnect();
    bleState = BLE_ERROR;
    return false;
  }
  if (DEBUG_LOG) {
    Serial.printf("ANCS chars notification=%d control=%d data=%d\n",
                  notificationSource != nullptr, controlPoint != nullptr, dataSource != nullptr);
  }

  notificationSource->setAuth(ESP_GATT_AUTH_REQ_NO_MITM);
  controlPoint->setAuth(ESP_GATT_AUTH_REQ_NO_MITM);
  dataSource->setAuth(ESP_GATT_AUTH_REQ_NO_MITM);

  bleState = BLE_AUTHORIZING;
  statusLine = "Authorizing notifications";
  redrawRequested = true;

  enableNotify(dataSource, onDataSource, "Data Source");
  enableNotify(notificationSource, onNotificationSource, "Notification Source");

  bleState = BLE_SUBSCRIBED;
  statusLine = "ANCS connected";
  lastBleError = "";
  scanRequested = false;
  resetScanBackoff();
  redrawRequested = true;
  return true;
}

void drawBoot(const String &phase) {
  M5.Display.fillScreen(TFT_WHITE);
  M5.Display.setTextColor(TFT_BLACK, TFT_WHITE);
  M5.Display.setTextDatum(top_left);
  M5.Display.setFont(&fonts::FreeSansBold18pt7b);
  M5.Display.drawString("M5Paper ANCS Board", 24, 32);
  M5.Display.setFont(&fonts::FreeSans12pt7b);
  M5.Display.drawString("FW " + String(FIRMWARE_VERSION), 24, 96);
  M5.Display.drawString("Phase " + phase, 24, 136);
}

void drawStatus(M5Canvas &c) {
  c.setFont(&fonts::FreeSans9pt7b);
  c.drawFastHLine(24, STATUS_Y - 18, SCREEN_W - 48, TFT_BLACK);
  c.drawString("BLE " + bleStateName() + "  " + statusLine, 24, STATUS_Y - 4);
  c.drawString("Room " + f1(sensors.temp) + " C  RH " + f1(sensors.humidity) + "%", 24, STATUS_Y - 36);
  c.drawRightString("Bat " + String(sensors.battery) + "% " + f1(sensors.voltage) + "V", SCREEN_W - 24, STATUS_Y - 36);
  c.drawRightString("FW " + String(FIRMWARE_VERSION), SCREEN_W - 24, STATUS_Y - 4);
}

void drawEmptyState(M5Canvas &c);

void drawNotificationRow(M5Canvas &c, const NotificationItem &item, int index, int y, int height) {
  c.setFont(&fonts::efontCN_16);
  c.drawString(String(index + 1) + ". " + categoryName(item.categoryId), 24, y);
  c.drawRightString(item.appId.length() ? item.appId : "ANCS", SCREEN_W - 24, y);

  c.setFont(&fonts::efontCN_24_b);
  wrapped(c, item.title.length() ? item.title : "(no title)", 24, y + 28, SCREEN_W - 48, 32, y + 74);

  c.setFont(&fonts::efontCN_16);
  String body = item.subtitle.length() ? item.subtitle + "  " + item.message : item.message;
  wrapped(c, body.length() ? body : "(no message)", 24, y + 80, SCREEN_W - 48, 22, y + height - 12);
  c.drawFastHLine(24, y + height - 1, SCREEN_W - 48, TFT_BLACK);
}

void drawNotificationList(M5Canvas &c) {
  if (notificationCount <= 0) {
    drawEmptyState(c);
    return;
  }

  int rows = max(1, (NOTIFICATION_LIST_BOTTOM - NOTIFICATION_LIST_TOP) / NOTIFICATION_ROW_H);
  int maxScroll = max(0, notificationCount - rows);
  if (notificationScroll < 0) notificationScroll = 0;
  if (notificationScroll > maxScroll) notificationScroll = maxScroll;

  c.setFont(&fonts::efontCN_16);
  c.drawString("Latest notifications", 24, 84);
  c.drawRightString(String(notificationScroll + 1) + "-" +
                        String(min(notificationCount, notificationScroll + rows)) +
                        " / " + String(notificationCount),
                    SCREEN_W - 24, 84);

  int y = NOTIFICATION_LIST_TOP;
  for (int i = 0; i < rows && notificationScroll + i < notificationCount; ++i) {
    drawNotificationRow(c, notifications[notificationScroll + i], notificationScroll + i, y, NOTIFICATION_ROW_H);
    y += NOTIFICATION_ROW_H;
  }

  c.setFont(&fonts::efontCN_16);
  c.drawString("A Newer  B Clear  C Older", 24, 812);
}

void drawEmptyState(M5Canvas &c) {
  c.setFont(&fonts::FreeSansBold18pt7b);
  c.drawString("Apple Notifications", 24, 96);
  c.setFont(&fonts::FreeSans12pt7b);
  int y = 174;
  y = wrapped(c, "Waiting for iPhone ANCS notifications.", 24, y, SCREEN_W - 48, 34, 300);
  y += 24;
  c.setFont(&fonts::FreeSans9pt7b);
  if (bleState == BLE_SUBSCRIBED) {
    y = wrapped(c, "ANCS is connected. On iPhone: Settings > Bluetooth > M5Paper ANCS > Share System Notifications must be ON.", 24, y, SCREEN_W - 48, 26, 500);
  } else {
    y = wrapped(c, "Keep Bluetooth enabled on the iPhone. If iOS asks for permission to share notifications, allow it.", 24, y, SCREEN_W - 48, 26, 460);
  }
  y += 20;
  y = wrapped(c, "Events " + String(notificationEventCount) + "  Data packets " + String(dataPacketCount), 24, y, SCREEN_W - 48, 26, 560);
  y += 12;
  y = wrapped(c, "A newer  B clear  C older.", 24, y, SCREEN_W - 48, 26, 620);
  if (lastScanDevice.length()) {
    y += 20;
    y = wrapped(c, "Last BLE seen: " + lastScanDevice, 24, y, SCREEN_W - 48, 26, 600);
  }
  if (lastBleError.length()) {
    wrapped(c, "Last error: " + lastBleError, 24, 600, SCREEN_W - 48, 26, 720);
  }
}

void drawBoard() {
  updateSensors();
  M5Canvas c(&M5.Display);
  c.createSprite(SCREEN_W, SCREEN_H);
  c.fillSprite(TFT_WHITE);
  c.setTextColor(TFT_BLACK, TFT_WHITE);
  c.setTextDatum(top_left);

  c.setFont(&fonts::FreeSans9pt7b);
  c.drawRightString(String(notificationCount) + " notifications", SCREEN_W - 24, 38);

  drawNotificationList(c);

  drawStatus(c);
  c.pushSprite(0, 0);
  c.deleteSprite();
}

void handleUserInput() {
  if (inputLocked()) return;
  updateDirectButtons();
  if (!buttonA.clicked && !buttonB.clicked && !buttonC.clicked) return;

  if (buttonA.clicked && notificationCount > 0) {
    notificationScroll = max(0, notificationScroll - 1);
  } else if (buttonB.clicked) {
    notificationCount = 0;
    notificationScroll = 0;
  } else if (buttonC.clicked && notificationCount > 0) {
    int rows = max(1, (NOTIFICATION_LIST_BOTTOM - NOTIFICATION_LIST_TOP) / NOTIFICATION_ROW_H);
    notificationScroll = min(max(0, notificationCount - rows), notificationScroll + 1);
  }
  inputCooldown(250);
  redrawRequested = true;
}

void heartbeat() {
  if (!DEBUG_LOG) return;
  if (millis() - lastHeartbeatMs < 3000) return;
  lastHeartbeatMs = millis();
  Serial.printf("alive ms=%lu state=%s count=%d btn=%d%d%d\n",
                millis(), bleStateName().c_str(), notificationCount,
                buttonA.stablePressed, buttonB.stablePressed, buttonC.stablePressed);
}

void serviceDetailQueue() {
  if (bleState != BLE_SUBSCRIBED || !bleClient || !bleClient->isConnected()) return;

  if (hasPendingDetail) {
    if (millis() - pendingDetailSinceMs > 15000) {
      NotificationItem *item = findOrCreateNotification(pendingDetailUid);
      if (item->message == "Queued for details from iPhone..." ||
          item->message == "Fetching notification details...") {
        item->message = "Details timed out. Notification event was received, but iPhone did not return attributes.";
      }
      if (DEBUG_LOG) Serial.printf("details timeout uid=%lu\n", static_cast<unsigned long>(pendingDetailUid));
      dataBuffer.clear();
      pendingDetailUid = 0;
      hasPendingDetail = false;
      pendingDetailSinceMs = 0;
      redrawRequested = true;
    }
    return;
  }

  if (detailQueueCount <= 0 || millis() - lastDetailRequestMs < 350) return;

  uint32_t uid = detailQueue[0];
  for (int i = 1; i < detailQueueCount; ++i) detailQueue[i - 1] = detailQueue[i];
  detailQueueCount--;
  lastDetailRequestMs = millis();

  NotificationItem *item = findOrCreateNotification(uid);
  item->message = "Fetching notification details...";
  redrawRequested = true;
  requestNotificationAttributes(uid);
}

void setup() {
  setupPowerManagement();
  esp_log_level_set("*", DEBUG_LOG ? ESP_LOG_INFO : ESP_LOG_WARN);
  Serial.begin(115200);
  delay(100);
  if (DEBUG_LOG) {
    Serial.println();
    Serial.println("M5Paper ANCS firmware");
    Serial.println("FW " + String(FIRMWARE_VERSION));
  }

  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.setEpdMode(epd_quality);
  M5.setTouchButtonHeight(0);
  setupTouchDisabled();
  setupDirectButtons();

  updateSensors(true);
  drawBoot("BLE");
  setupBle();
  delay(800);
  drawBoard();
  lastDrawMs = millis();
}

void loop() {
  handleUserInput();
  runM5MaintenanceUpdate();

  if (doConnect) {
    if (!connectAncs()) {
      statusLine = "Connect failed";
      scanRequested = true;
      if (DEBUG_LOG) Serial.println("ANCS connect failed");
    }
    doConnect = false;
    redrawRequested = true;
  }

  if (scanRequested && bleState != BLE_SUBSCRIBED) {
    startScan();
  }

  updateSensors();
  serviceDetailQueue();
  uint32_t now = millis();
  if (redrawRequested && (lastDrawMs == 0 || now - lastDrawMs >= redrawIntervalMs())) {
    redrawRequested = false;
    drawBoard();
    lastDrawMs = millis();
  }
  heartbeat();
  delay(loopDelayMs());
}
