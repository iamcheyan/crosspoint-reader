#pragma once

#include <HalStorage.h>
#include <cstring>

namespace later {
constexpr const char* kSyncLogPath = "/later-reading-sync.log";

inline void beginSyncLog() {
  HalFile file;
  if (Storage.openFileForWrite("LATER", kSyncLogPath, file)) {
    constexpr char text[] = "sync begin\nwifi: start\n";
    file.write(text, sizeof(text) - 1);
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
