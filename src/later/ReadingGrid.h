#pragma once

#include <algorithm>

namespace later {
// Selection zero is the tab band. A short last page keeps the full page's grid.
struct ReadingGrid {
  const int height;
  const int capacity;
  const int pages;
  const int first;

  ReadingGrid(int height, int minimum, int count, int selection)
      : height(height),
        capacity(std::max(1, height / minimum)),
        pages((count + capacity - 1) / capacity),
        first(std::max(0, std::min(selection, count) - 1) / capacity * capacity) {}

  int edge(int i) const { return i * height / capacity; }
};
}  // namespace later
