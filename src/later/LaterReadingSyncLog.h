#pragma once

#include <HalStorage.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace later {
constexpr const char* kSyncLogPath = "/later-reading-sync.log";

inline void syncTimestamp(char (&buffer)[32]) {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  if (now > 0 && gmtime_r(&now, &utc)) {
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
  } else {
    std::strncpy(buffer, "time-unavailable", sizeof(buffer));
  }
}

inline void beginSyncLog() {
  HalFile file;
  if (Storage.openFileForWrite("LATER", kSyncLogPath, file)) {
    char timestamp[32]{};
    syncTimestamp(timestamp);
    char text[96];
    const int size = std::snprintf(text, sizeof(text), "sync started: %s\nsync begin\nwifi: start\n", timestamp);
    if (size > 0) file.write(text, std::min(static_cast<size_t>(size), sizeof(text) - 1));
    file.close();
  }
}

inline void syncLogLine(const char* text) {
  auto file = Storage.open(kSyncLogPath, O_WRONLY | O_APPEND);
  if (!file) return;
  file.write(text, std::strlen(text));
  file.write("\n", 1);
  file.close();
}
}  // namespace later
