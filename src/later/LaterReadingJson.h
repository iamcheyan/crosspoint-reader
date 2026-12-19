#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>

#include <cstddef>
#include <cstdlib>

#include "LaterReadingCore.h"

namespace later {

// Bound the filtered tree (including ArduinoJson's temporary strings), not just the input file.
class ArticleAllocator final : public ArduinoJson::Allocator {
  struct alignas(std::max_align_t) Header {
    size_t bytes;
  };
  size_t remaining_ = 32 * 1024;

 public:
  void* allocate(size_t bytes) override { return reallocate(nullptr, bytes); }
  void deallocate(void* ptr) override {
    if (!ptr) return;
    auto* header = static_cast<Header*>(ptr) - 1;
    remaining_ += header->bytes;
    std::free(header);
  }
  void* reallocate(void* ptr, size_t bytes) override {
    auto* old = ptr ? static_cast<Header*>(ptr) - 1 : nullptr;
    const size_t available = remaining_ + (old ? old->bytes : 0);
    if (bytes > available) return nullptr;
    const size_t total = bytes + sizeof(Header);
    if (total > available || ESP.getFreeHeap() < total + 16384) return nullptr;
    auto* header = static_cast<Header*>(std::realloc(old, total));
    if (!header) return nullptr;
    header->bytes = total;
    remaining_ = available - total;
    return header + 1;
  }
};

inline bool readArticleJson(const std::string& path, JsonDocument& doc, const JsonDocument& filter) {
  HalFile file;
  if (filter.overflowed() || !Storage.openFileForRead("LATER", path, file) || file.size() > kMaxArticleBytes)
    return false;
  struct Reader {
    HalFile& file;
    uint8_t buffer[256];
    int pos = 0;
    int count = 0;
    int read() {
      if (pos >= count) {
        count = file.read(buffer, sizeof(buffer));
        if (count <= 0) return -1;
        pos = 0;
      }
      return buffer[pos++];
    }
  } reader{file, {}};
  return !deserializeJson(doc, reader, DeserializationOption::Filter(filter)) && doc.is<JsonObjectConst>();
}

}  // namespace later
