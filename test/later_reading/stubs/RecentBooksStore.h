#pragma once
#include <string>
#include <vector>

struct RecentBook {
  std::string path;
};
inline struct TestRecentBooks {
  std::vector<RecentBook> books;
  const auto& getBooks() const { return books; }
} RECENT_BOOKS;
