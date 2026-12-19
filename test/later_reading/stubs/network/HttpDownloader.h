#pragma once

#include <HalStorage.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

class HttpDownloader {
 public:
  using Header = std::pair<std::string, std::string>;
  enum DownloadError { OK = 0, HTTP_ERROR, FILE_ERROR, ABORTED, UNAUTHORIZED };
  static constexpr uint32_t MIN_TLS_FREE_HEAP = 40000;
  static constexpr uint32_t MIN_TLS_MAX_ALLOC = 20000;

  static DownloadError downloadToFile(const std::string& url, const std::string& destPath,
                                      std::function<void(size_t, size_t)> = nullptr, const bool* = nullptr,
                                      const std::string& = "", const std::string& = "", const std::vector<Header>& = {},
                                      bool = false, size_t maxBytes = 0) {
    const size_t marker = url.find("/main/");
    if (marker == std::string::npos) return HTTP_ERROR;
    const std::string relative = url.substr(marker + 6);
    const char* fail = std::getenv("LATER_TEST_FAIL");
    if (fail && relative.find(fail) != std::string::npos) return HTTP_ERROR;
    const char* sourceRoot = std::getenv("LATER_TEST_SOURCE");
    if (!sourceRoot) return FILE_ERROR;
    std::ifstream input(std::filesystem::path(sourceRoot) / relative, std::ios::binary);
    if (!input) return HTTP_ERROR;
    std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (content.empty() || (maxBytes != 0 && content.size() > maxBytes)) return HTTP_ERROR;
    String stringContent(content);
    if (!Storage.writeFile(destPath.c_str(), stringContent)) return FILE_ERROR;
    return OK;
  }
};
