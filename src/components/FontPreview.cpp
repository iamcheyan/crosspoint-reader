#include "FontPreview.h"

#include <GfxRenderer.h>

#include <algorithm>

bool FontPreview::draw(const GfxRenderer& renderer, const char* path, const int x, const int y, const int maxWidth,
                       const int maxHeight) {
  if (maxWidth <= 0 || maxHeight <= 0 || !Storage.openFileForRead("FONT", path, file_)) return false;
  if (file_.fileSize() > MAX_FILE_BYTES || bitmap_.parseHeaders() != BmpReaderError::Ok || !bitmap_.is1Bit() ||
      bitmap_.getWidth() <= 0 || bitmap_.getWidth() > MAX_PREVIEW_WIDTH || bitmap_.getHeight() <= 0 ||
      bitmap_.getHeight() > MAX_PREVIEW_HEIGHT || bitmap_.getRowBytes() > static_cast<int>(sizeof(row_))) {
    file_.close();
    return false;
  }

  const int sourceWidth = bitmap_.getWidth();
  const int sourceHeight = bitmap_.getHeight();
  int width = std::min(sourceWidth, maxWidth);
  int height = sourceHeight * width / sourceWidth;
  if (height > maxHeight) {
    height = maxHeight;
    width = sourceWidth * height / sourceHeight;
  }
  if (width <= 0 || height <= 0) {
    file_.close();
    return false;
  }
  const int left = x + (maxWidth - width) / 2;
  const int top = y + (maxHeight - height) / 2;
  renderer.fillRect(left, top, width, height, false);
  bool complete = true;
  for (int row = 0; row < height; row++) {
    if (bitmap_.readRowGray(row * sourceHeight / height, gray_, row_) != BmpReaderError::Ok) {
      complete = false;
      break;
    }
    for (int column = 0; column < width; column++) {
      if (gray_[column * sourceWidth / width] < 128) renderer.drawPixel(left + column, top + row, true);
    }
  }
  file_.close();
  if (complete) {
    renderer.preserveImagePolarity(left, top, width, height);
  } else {
    renderer.fillRect(left, top, width, height, false);
  }
  return complete;
}
