#include "ReadingBar.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>

#include <algorithm>
#include <cstdio>

#include "fontIds.h"

namespace readingBar {
int height(const GfxRenderer& renderer) { return std::max(36, renderer.getLineHeight(SMALL_FONT_ID) + 8); }

void draw(const GfxRenderer& renderer, const char* label, int page, int pages, bool off) {
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int width = renderer.getScreenWidth();
  const int h = height(renderer);
  const int y = renderer.getScreenHeight() - bottom - h;
  const int textY = y + (h - renderer.getLineHeight(SMALL_FONT_ID)) / 2;
  const bool ink = !off;
  renderer.fillRect(0, y, width, h + bottom, off);
  if (!off) renderer.drawLine(left, y, width - right - 1, y);

  const int level = std::min<int>(100, powerManager.getBatteryPercentage());
  const bool charging = gpio.isUsbConnected();
  int x = width - right - 44;
  const int by = y + h / 2 - 6;
  renderer.drawRect(x, by, 22, 12, ink);
  renderer.fillRect(x + 22, by + 3, 2, 6, ink);
  const int fill = (18 * level + 50) / 100;
  if (fill) renderer.fillRect(x + 2, by + 2, fill, 8, ink);
  auto rightText = [&](const char* text, int gap) {
    x -= gap + renderer.getTextWidth(SMALL_FONT_ID, text);
    renderer.drawText(SMALL_FONT_ID, x, textY, text, ink);
  };
  char buffer[32];
  if (off || charging || level <= 15) {
    snprintf(buffer, sizeof(buffer), "%s%d%%", charging ? "+" : "", level);
    rightText(buffer, 8);
  }
  if (pages > 0) {
    snprintf(buffer, sizeof(buffer), "%d / %d", page, pages);
    rightText(buffer, 22);
  }
  const int available = x - left - 34;
  if (!label || !*label || available <= 0) return;
  if (renderer.getTextWidth(SMALL_FONT_ID, label) <= available) {
    renderer.drawText(SMALL_FONT_ID, left + 20, textY, label, ink);
  } else {
    const auto clipped = renderer.truncatedText(SMALL_FONT_ID, label, available);
    renderer.drawText(SMALL_FONT_ID, left + 20, textY, clipped.c_str(), ink);
  }
}
}  // namespace readingBar
