#pragma once

#include <Arduino.h>
#include <SD.h>
#include "book_storage.h"

class SerialMaintenance {
 public:
  void begin();
  bool update(BookStorage &storage, bool active, bool &activateMaintenance);

 private:
  String line_;

  bool processLine(const String &line, BookStorage &storage, bool active, bool &activateMaintenance);
  bool ensureSd();
  bool validPath(const String &path) const;
  bool removeRecursive(const String &path);
  bool removeChildren(const String &path);
  bool ensureParentDirs(const String &path);
  void listDir(const String &path);
  void receiveFile(const String &path, uint32_t size);
};
