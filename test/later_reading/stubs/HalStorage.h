#pragma once

#include <Arduino.h>
#include <fcntl.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

inline std::filesystem::path laterTestPath(const std::string& path) {
  const char* root = std::getenv("LATER_TEST_ROOT");
  if (root && root[0] != '\0' && path.starts_with('/')) return std::filesystem::path(root) / path.substr(1);
  return path;
}

class HalFile {
 public:
  FILE* file = nullptr;
  bool directory = false;
  std::string directoryPath;
  std::vector<std::string> entries;
  size_t entryIndex = 0;

  HalFile() = default;
  ~HalFile() { close(); }
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;
  HalFile(HalFile&& other) noexcept
      : file(other.file),
        directory(other.directory),
        directoryPath(std::move(other.directoryPath)),
        entries(std::move(other.entries)),
        entryIndex(other.entryIndex) {
    other.file = nullptr;
    other.directory = false;
  }
  HalFile& operator=(HalFile&& other) noexcept {
    if (this != &other) {
      close();
      file = other.file;
      directory = other.directory;
      directoryPath = std::move(other.directoryPath);
      entries = std::move(other.entries);
      entryIndex = other.entryIndex;
      other.file = nullptr;
      other.directory = false;
    }
    return *this;
  }

  explicit operator bool() const { return file != nullptr || directory; }
  bool seek(size_t pos) { return file && std::fseek(file, pos, SEEK_SET) == 0; }
  bool isOpen() const { return file != nullptr; }
  bool isDirectory() const { return directory; }
  size_t write(const void* data, size_t size) { return file ? std::fwrite(data, 1, size, file) : 0; }
  void flush() {
    if (file) std::fflush(file);
  }
  int read(void* data, size_t size) { return file ? std::fread(data, 1, size, file) : 0; }
  bool close() {
    if (file) {
      const bool ok = std::fclose(file) == 0;
      file = nullptr;
      return ok;
    }
    directory = false;
    return true;
  }
  size_t fileSize() const {
    if (!file) return 0;
    const long here = std::ftell(file);
    std::fseek(file, 0, SEEK_END);
    const long end = std::ftell(file);
    std::fseek(file, here, SEEK_SET);
    return end < 0 ? 0 : static_cast<size_t>(end);
  }
  size_t size() const { return fileSize(); }
  HalFile openNextFile() {
    if (!directory || entryIndex >= entries.size()) return {};
    const std::filesystem::path child = std::filesystem::path(directoryPath) / entries[entryIndex++];
    std::error_code ec;
    if (std::filesystem::is_directory(child, ec)) {
      HalFile result;
      result.directory = true;
      result.directoryPath = child.string();
      for (const auto& entry : std::filesystem::directory_iterator(child, ec)) {
        result.entries.push_back(entry.path().filename().string());
      }
      return result;
    }
    HalFile result;
    result.file = std::fopen(child.c_str(), "rb");
    return result;
  }
  size_t getName(char* out, size_t len) {
    if (!out || len == 0) return 0;
    const std::filesystem::path path(directoryPath.empty() ? "" : directoryPath);
    const std::string name = path.filename().string();
    std::snprintf(out, len, "%s", name.c_str());
    return std::min(name.size(), len - 1);
  }
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }
  bool exists(const char* path) { return std::filesystem::exists(laterTestPath(path)); }
  bool ensureDirectoryExists(const char* path) {
    std::error_code ec;
    std::filesystem::create_directories(laterTestPath(path), ec);
    return !ec;
  }
  bool mkdir(const char* path, bool = true) {
    std::error_code ec;
    std::filesystem::create_directories(laterTestPath(path), ec);
    return !ec;
  }
  bool openFileForRead(const char*, const char* path, HalFile& out) {
    auto resolved = laterTestPath(path);
    std::error_code ec;
    if (std::filesystem::is_directory(resolved, ec)) return false;
    out.file = std::fopen(resolved.c_str(), "rb");
    return out.file != nullptr;
  }
  bool openFileForRead(const char*, const std::string& path, HalFile& out) {
    return openFileForRead("", path.c_str(), out);
  }
  bool openFileForWrite(const char*, const char* path, HalFile& out) {
    auto resolved = laterTestPath(path);
    std::error_code ec;
    std::filesystem::create_directories(resolved.parent_path(), ec);
    out.file = std::fopen(resolved.c_str(), "wb");
    return out.file != nullptr;
  }
  bool openFileForWrite(const char*, const std::string& path, HalFile& out) {
    return openFileForWrite("", path.c_str(), out);
  }
  HalFile open(const char* path, int flags = O_RDONLY) {
    HalFile result;
    const auto resolved = laterTestPath(path);
    if (flags & O_WRONLY) {
      if (!std::filesystem::exists(resolved)) return result;
      result.file = std::fopen(resolved.c_str(), "ab");
      return result;
    }
    std::error_code ec;
    if (!std::filesystem::is_directory(resolved, ec)) return result;
    result.directory = true;
    result.directoryPath = resolved.string();
    for (const auto& entry : std::filesystem::directory_iterator(resolved, ec)) {
      result.entries.push_back(entry.path().filename().string());
    }
    return result;
  }
  bool readFileToString(const char*, const std::string& path, size_t cap, std::string& out) {
    // Large articles must go through buffered reads, never a contiguous input string.
    if (cap > 64 * 1024) return false;
    std::ifstream input(laterTestPath(path), std::ios::binary);
    if (!input) return false;
    std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (data.empty() || data.size() > cap) return false;
    out = std::move(data);
    return true;
  }
  bool writeFile(const char* path, const String& content) {
    const auto resolved = laterTestPath(path);
    std::error_code ec;
    std::filesystem::create_directories(resolved.parent_path(), ec);
    std::ofstream output(resolved, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(output);
  }
  bool replaceFile(const char* temp, const char* dest) {
    std::error_code ec;
    if (const char* fail = std::getenv("FAIL_REPLACE"); fail && std::string(dest).ends_with(fail)) return false;
    auto from = laterTestPath(temp);
    auto to = laterTestPath(dest);
    // Opt in to the SDCardManager publication sequence and simulated power loss.
    if (const char* stage = std::getenv("LATER_REPLACE_INTERRUPT")) {
      const auto backup = std::filesystem::path(to.string() + ".bak");
      if (std::filesystem::exists(backup)) return false;
      if (std::string(stage) == "before-backup") return false;
      const bool previous = std::filesystem::exists(to);
      if (previous) {
        std::filesystem::rename(to, backup, ec);
        if (ec) return false;
      }
      if (std::string(stage) == "after-backup") return false;
      std::filesystem::rename(from, to, ec);
      if (ec) return false;
      if (std::string(stage) == "after-replace") return false;
      if (previous) std::filesystem::remove(backup, ec);
      return !ec;
    }
    std::filesystem::remove(to, ec);
    ec.clear();
    std::filesystem::rename(from, to, ec);
    return !ec;
  }
  bool rename(const char* from, const char* to) {
    if (std::getenv("READ_ONLY")) return false;
    std::error_code ec;
    std::filesystem::rename(laterTestPath(from), laterTestPath(to), ec);
    return !ec;
  }
  bool remove(const char* path) {
    if (std::getenv("READ_ONLY")) return false;
    std::error_code ec;
    return std::filesystem::remove(laterTestPath(path), ec);
  }
  bool removeDir(const char* path) {
    std::error_code ec;
    std::filesystem::remove_all(laterTestPath(path), ec);
    return !ec;
  }
};

#define Storage HalStorage::getInstance()
