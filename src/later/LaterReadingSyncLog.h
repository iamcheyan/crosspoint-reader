#pragma once

#include <HalStorage.h>

#include <algorithm>
#include <cstring>

#include "util/LogTimestamp.h"

namespace later {
constexpr const char* kSyncLogPath = "/later-reading-sync.log";

inline void writeSyncLogPrefix(HalFile& file) {
  char timestamp[32];
  formatLogTimestamp(timestamp, sizeof(timestamp));
  file.write("[", 1);
  file.write(timestamp, std::strlen(timestamp));
  file.write("] ", 2);
}

inline void writeSyncLogLine(HalFile& file, const char* text, const size_t length) {
  writeSyncLogPrefix(file);
  if (length) file.write(text, length);
  file.write("\n", 1);
}

inline void writeSyncLogText(HalFile& file, const char* text, const size_t length) {
  const char* line = text;
  const char* const end = text + length;
  while (line < end) {
    const char* newline = static_cast<const char*>(std::memchr(line, '\n', end - line));
    const char* lineEnd = newline ? newline : end;
    writeSyncLogLine(file, line, static_cast<size_t>(lineEnd - line));
    line = newline ? newline + 1 : end;
  }
  if (length == 0 || text[length - 1] == '\n') writeSyncLogLine(file, "", 0);
}

inline void beginSyncLog() {
  HalFile file;
  if (!Storage.openFileForWrite("LATER", kSyncLogPath, file)) return;
  writeSyncLogLine(file, "sync begin", sizeof("sync begin") - 1);
  writeSyncLogLine(file, "wifi: start", sizeof("wifi: start") - 1);
  file.close();
}

inline void syncLogLine(const char* text) {
  auto file = Storage.open(kSyncLogPath, O_WRONLY | O_APPEND);
  if (!file) return;
  writeSyncLogText(file, text, std::strlen(text));
  file.close();
}
}  // namespace later
