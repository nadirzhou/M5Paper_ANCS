#include "serial_maintenance.h"

#if __has_include("reader_config.h")
#include "reader_config.h"
#else
#include "reader_config.example.h"
#endif

void SerialMaintenance::begin() {
  line_.reserve(512);
  Serial.println("READY M5PAPER_READER_SERIAL_V1");
}

bool SerialMaintenance::update(BookStorage &storage, bool active, bool &activateMaintenance) {
  bool changed = false;
  while (Serial.available()) {
    char ch = static_cast<char>(Serial.read());
    if (ch == '\r') {
      continue;
    }
    if (ch == '\n') {
      String command = line_;
      line_ = "";
      command.trim();
      if (command.length()) {
        changed = processLine(command, storage, active, activateMaintenance) || changed;
      }
      continue;
    }
    if (line_.length() < 511) {
      line_ += ch;
    } else {
      line_ = "";
      Serial.println("ERR LINE_TOO_LONG");
    }
  }
  return changed;
}

bool SerialMaintenance::processLine(const String &line, BookStorage &storage, bool active, bool &activateMaintenance) {
  int firstSpace = line.indexOf(' ');
  String command = firstSpace >= 0 ? line.substring(0, firstSpace) : line;
  String rest = firstSpace >= 0 ? line.substring(firstSpace + 1) : "";
  command.toUpperCase();
  rest.trim();

  if (command == "PING") {
    Serial.println("OK PONG");
    return false;
  }

  if (command == "MAINTAIN") {
    activateMaintenance = true;
    Serial.println("OK MAINTAIN");
    return false;
  }

  if (command == "HELP") {
    Serial.println("OK COMMANDS MAINTAIN PING SDINFO LIST MKDIR DELETE RENAME FORMAT WIPEBOOKS PUT");
    return false;
  }

  if (command == "RENAME") {
    if (!ensureSd()) {
      Serial.println("ERR SD_NOT_MOUNTED");
      return false;
    }
    int separator = rest.indexOf('|');
    if (separator < 0) {
      Serial.println("ERR USAGE RENAME /old/path|/new/path");
      return false;
    }
    String from = rest.substring(0, separator);
    String to = rest.substring(separator + 1);
    from.trim();
    to.trim();
    if (!validPath(from) || !validPath(to)) {
      Serial.println("ERR BAD_PATH");
      return false;
    }
    if (!ensureParentDirs(to)) {
      Serial.println("ERR MKDIR");
      return false;
    }
    if (SD.exists(to) && !SD.remove(to)) {
      Serial.println("ERR TARGET_EXISTS");
      return false;
    }
    bool ok = SD.rename(from, to);
    Serial.println(ok ? "OK RENAME" : "ERR RENAME");
    if (ok) storage.scanBooks();
    return ok;
  }

  if (!active) {
    Serial.println("ERR MAINTENANCE_REQUIRED");
    return false;
  }

  if (!ensureSd()) {
    Serial.println("ERR SD_NOT_MOUNTED");
    return false;
  }

  if (command == "SDINFO") {
    Serial.print("OK SDINFO total=");
    Serial.print(static_cast<uint32_t>(SD.totalBytes() / 1024));
    Serial.print("KB used=");
    Serial.print(static_cast<uint32_t>(SD.usedBytes() / 1024));
    Serial.println("KB");
    return false;
  }

  if (command == "LIST") {
    listDir(rest.length() ? rest : "/books");
    return false;
  }

  if (command == "MKDIR") {
    if (!validPath(rest)) {
      Serial.println("ERR BAD_PATH");
      return false;
    }
    Serial.println(SD.mkdir(rest) || SD.exists(rest) ? "OK MKDIR" : "ERR MKDIR");
    return true;
  }

  if (command == "DELETE") {
    if (!validPath(rest)) {
      Serial.println("ERR BAD_PATH");
      return false;
    }
    bool ok = removeRecursive(rest);
    Serial.println(ok ? "OK DELETE" : "ERR DELETE");
    if (ok) storage.scanBooks();
    return ok;
  }

  if (command == "FORMAT") {
    bool ok = removeChildren("/");
    SD.mkdir("/books");
    Serial.println(ok ? "OK FORMAT" : "ERR FORMAT");
    storage.scanBooks();
    return true;
  }

  if (command == "WIPEBOOKS") {
    removeChildren("/books");
    SD.mkdir("/books");
    Serial.println("OK WIPEBOOKS");
    storage.scanBooks();
    return true;
  }

  if (command == "PUT") {
    int lastSpace = rest.lastIndexOf(' ');
    if (lastSpace < 0) {
      Serial.println("ERR USAGE PUT /books/name.txt size");
      return false;
    }
    String path = rest.substring(0, lastSpace);
    String sizeText = rest.substring(lastSpace + 1);
    path.trim();
    sizeText.trim();
    uint32_t size = static_cast<uint32_t>(strtoul(sizeText.c_str(), nullptr, 10));
    if (!validPath(path) || size == 0) {
      Serial.println("ERR BAD_PUT");
      return false;
    }
    receiveFile(path, size);
    storage.scanBooks();
    return true;
  }

  Serial.println("ERR UNKNOWN_COMMAND");
  return false;
}

bool SerialMaintenance::ensureSd() {
  if (SD.cardType() != CARD_NONE) {
    return true;
  }
  SPI.begin(READER_SD_SCK, READER_SD_MISO, READER_SD_MOSI, READER_SD_CS);
  return SD.begin(READER_SD_CS, SPI, 4000000) && SD.cardType() != CARD_NONE;
}

bool SerialMaintenance::validPath(const String &path) const {
  return path.startsWith("/") && path.indexOf("..") < 0 && path.indexOf('\\') < 0;
}

bool SerialMaintenance::removeRecursive(const String &path) {
  File entry = SD.open(path);
  if (!entry) {
    return false;
  }
  if (!entry.isDirectory()) {
    entry.close();
    return SD.remove(path);
  }
  entry.close();
  bool ok = removeChildren(path);
  return SD.rmdir(path) && ok;
}

bool SerialMaintenance::removeChildren(const String &path) {
  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }

  bool ok = true;
  for (File child = dir.openNextFile(); child; child = dir.openNextFile()) {
    String name = child.name();
    bool isDir = child.isDirectory();
    child.close();
    if (!name.startsWith("/")) {
      name = path.endsWith("/") ? path + name : path + "/" + name;
    }
    if (isDir) {
      ok = removeRecursive(name) && ok;
    } else {
      ok = SD.remove(name) && ok;
    }
  }
  dir.close();
  return ok;
}

bool SerialMaintenance::ensureParentDirs(const String &path) {
  int slash = path.indexOf('/', 1);
  while (slash > 0) {
    String dir = path.substring(0, slash);
    if (!SD.exists(dir) && !SD.mkdir(dir)) {
      return false;
    }
    slash = path.indexOf('/', slash + 1);
  }
  return true;
}

void SerialMaintenance::listDir(const String &path) {
  if (!validPath(path)) {
    Serial.println("ERR BAD_PATH");
    return;
  }
  File dir = SD.open(path);
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    Serial.println("ERR NOT_DIR");
    return;
  }
  Serial.println("OK LIST_BEGIN");
  for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
    Serial.print(file.isDirectory() ? "DIR " : "FILE ");
    Serial.print(file.name());
    Serial.print(" ");
    Serial.println(static_cast<uint32_t>(file.size()));
    file.close();
  }
  dir.close();
  Serial.println("OK LIST_END");
}

void SerialMaintenance::receiveFile(const String &path, uint32_t size) {
  if (!ensureParentDirs(path)) {
    Serial.println("ERR MKDIR");
    return;
  }
  File file = SD.open(path, FILE_WRITE);
  if (!file) {
    Serial.println("ERR OPEN_WRITE");
    return;
  }

  Serial.println("READY PUT");
  uint8_t buffer[512];
  uint32_t remaining = size;
  uint32_t written = 0;
  uint32_t lastByteMs = millis();

  while (remaining > 0) {
    int available = Serial.available();
    if (available <= 0) {
      if (millis() - lastByteMs > 15000) {
        file.close();
        SD.remove(path);
        Serial.println("ERR PUT_TIMEOUT");
        return;
      }
      delay(1);
      continue;
    }

    size_t chunk = min(static_cast<uint32_t>(min(available, static_cast<int>(sizeof(buffer)))), remaining);
    int got = Serial.readBytes(buffer, chunk);
    if (got <= 0) {
      continue;
    }
    lastByteMs = millis();
    size_t out = file.write(buffer, got);
    written += out;
    remaining -= got;
    if (out != static_cast<size_t>(got)) {
      file.close();
      SD.remove(path);
      Serial.println("ERR WRITE");
      return;
    }
  }

  file.flush();
  file.close();
  Serial.print("OK PUT ");
  Serial.println(written);
}
