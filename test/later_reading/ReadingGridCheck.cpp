#include <gtest/gtest.h>

#include "ReadingGrid.h"

TEST(LaterReadingGrid, WholeRowsAndStableLastPage) {
  for (int h : {704, 701, 703, 705, 440, 399}) {
    for (int minRow : {88, 104, 124, 60}) {
      const int n = h / minRow;
      for (int count : {0, 1, n - 1, n, n + 1, 3 * n}) {
        for (int i = 0; i <= count; ++i) {
          later::ReadingGrid g(h, minRow, count, i);
          EXPECT_EQ(g.capacity, n);
          EXPECT_EQ(g.edge(0), 0);
          EXPECT_EQ(g.edge(n), h);
          EXPECT_EQ(g.pages, (count + n - 1) / n);
          EXPECT_EQ(g.first, i ? (i - 1) / n * n : 0);
          for (int j = 0; j < n; ++j) {
            const int row = g.edge(j + 1) - g.edge(j);
            EXPECT_GE(row, minRow);
            EXPECT_GE(row, h / n);
            EXPECT_LE(row, h / n + 1);
          }
        }
      }
    }
  }
}
