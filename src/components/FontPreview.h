#pragma once

#include <Bitmap.h>
#include <HalStorage.h>

#include <cstddef>
#include <cstdint>

class GfxRenderer;

// Activity-owned scratch; no full image or font is loaded for a catalog sample.
class FontPreview {
 public:
  static constexpr int MAX_PREVIEW_WIDTH = 384;
  static constexpr int MAX_PREVIEW_HEIGHT = 128;
  static constexpr size_t MAX_FILE_BYTES = 62 + ((MAX_PREVIEW_WIDTH + 31) / 32) * 4 * MAX_PREVIEW_HEIGHT;

  bool draw(const GfxRenderer& renderer, const char* path, int x, int y, int maxWidth, int maxHeight);

 private:
  HalFile file_;
  Bitmap bitmap_{file_, false};
  uint8_t gray_[MAX_PREVIEW_WIDTH]{};
  uint8_t row_[((MAX_PREVIEW_WIDTH + 31) / 32) * 4]{};
};
