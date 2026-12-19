#pragma once

#include <Arduino.h>
#include <sys/time.h>

#include <cstddef>
#include <cstdio>
#include <ctime>

inline void formatLogTimestamp(char* buffer, const size_t size) {
  if (!buffer || size == 0) return;
  constexpr time_t kMinimumTrustedEpoch = 1735689600;  // 2025-01-01 UTC
  constexpr time_t kMaximumTrustedEpoch = 4102444800;  // 2100-01-01 UTC
  timeval now{};
  if (gettimeofday(&now, nullptr) == 0 && now.tv_sec >= kMinimumTrustedEpoch && now.tv_sec < kMaximumTrustedEpoch &&
      now.tv_usec >= 0 && now.tv_usec < 1000000) {
    std::tm utc{};
    if (gmtime_r(&now.tv_sec, &utc)) {
      std::snprintf(buffer, size, "%04d-%02d-%02dT%02d:%02d:%02d.%03ldZ", utc.tm_year + 1900, utc.tm_mon + 1,
                    utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec, static_cast<long>(now.tv_usec / 1000));
      return;
    }
  }
  std::snprintf(buffer, size, "uptime+%010lu-ms", static_cast<unsigned long>(millis()));
}
