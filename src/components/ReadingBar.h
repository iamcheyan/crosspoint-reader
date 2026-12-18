#pragma once

class GfxRenderer;

namespace readingBar {
int height(const GfxRenderer& renderer);
void draw(const GfxRenderer& renderer, const char* label, int page = 0, int pages = 0, bool off = false);
}  // namespace readingBar
