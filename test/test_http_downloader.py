#!/usr/bin/env python3
"""Exercise HttpDownloader with host-side storage and an offline HTTP client."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def test_post_begin_failure_cleans_staging_file():
    with tempfile.TemporaryDirectory(prefix="http-downloader-") as tmp:
        tmp = Path(tmp)
        headers = {
            "Arduino.h": '''#pragma once
struct Esp { unsigned getFreeHeap() { return 0; } unsigned getMaxAllocHeap() { return 0; } };
extern Esp ESP;
''',
            "Logging.h": '''#pragma once
#define LOG_DBG(...) ((void)0)
#define LOG_ERR(...) ((void)0)
''',
            "esp_wifi.h": '''#pragma once
using wifi_ps_type_t = int; using esp_err_t = int;
constexpr int ESP_OK = 0, WIFI_PS_MIN_MODEM = 1, WIFI_PS_NONE = 0;
inline int esp_wifi_get_ps(int* p) { *p = WIFI_PS_MIN_MODEM; return ESP_OK; }
inline int esp_wifi_set_ps(int) { return ESP_OK; }
''',
            "HalStorage.h": '''#pragma once
#include <cstdint>
#include <cstddef>
#include <map>
#include <string>
extern std::map<std::string, std::string> files;
extern bool handleOpen, removedWhileOpen, failClose, replaced;
struct HalFile {
  bool open = false;
  ~HalFile() { if (open) close(); }
  bool isOpen() const { return open; }
  std::string path;
  bool close() { open = false; handleOpen = false; return !failClose; }
  size_t write(const uint8_t* data, size_t n) { files[path].append(reinterpret_cast<const char*>(data), n); return n; }
};
struct FakeStorage {
  bool remove(const char* p) { if (handleOpen) { removedWhileOpen = true; return false; } return files.erase(p); }
  bool openFileForWrite(const char*, const char* p, HalFile& f) {
    files[p] = ""; f.path = p; f.open = handleOpen = true; return true;
  }
  bool replaceFile(const char*, const char*) { replaced = true; return false; }
};
extern FakeStorage Storage;
''',
            "ResumableFetch.h": '''#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <string>
extern bool beginOk, responseComplete;
extern size_t responseBytes;
namespace freeink {
struct SecureHttpClient {
  bool begin(const std::string&) { return beginOk; }
  void setTimeout(int) {} void setInsecure() {} void setUserAgent(const std::string&) {}
  void setBasicAuth(const std::string&, const std::string&) {}
  void addHeader(const std::string&, const std::string&) {}
  bool wasAborted = false;
  int getStatus() const { return 200; } bool aborted() const { return wasAborted; }
  bool responseComplete() const { return ::responseComplete; }
  bool hasContentLength() const { return true; } size_t getContentLength() const { return 1; }
  std::string getHeader(const std::string&) { return {}; }
  std::string getCombinedHeader(const std::string&) { return {}; }
  static bool resolveUrl(const std::string&, const std::string&, std::string&) { return false; }
  template<class F> int GET(F sink) { std::string data(responseBytes, 'x'); sink(reinterpret_cast<const uint8_t*>(data.data()), data.size()); return 200; }
  template<class F> int sendRequest(const char*, const uint8_t*, size_t, F sink) { std::string data(responseBytes, 'x'); sink(reinterpret_cast<const uint8_t*>(data.data()), data.size()); return 200; }
  template<class F, class C> int sendRequest(const char*, const uint8_t*, size_t, F sink, C abort) {
    if (abort()) { wasAborted = true; return -1; }
    const uint8_t data[] = {42}; sink(data, sizeof(data));
    return 200;
  }
};
struct FetchSink {
  std::function<bool(const uint8_t*, size_t)> write;
  std::function<bool()> rewind;
  std::function<void(size_t, size_t)> progress;
};
struct FetchOptions { bool redirectToHttp = false; };
struct FetchResult { size_t bytes = 0, total = 0; int status = -1; bool aborted = false, stopped = false, complete = false; };
inline std::string fetchOrigin(const std::string&) { return {}; }
template<class F, class C> FetchResult fetchResumable(const std::string&, const FetchOptions&, F setup, const FetchSink& sink, C abort) {
  SecureHttpClient client; setup(client, true);
  FetchResult result; result.status = 200;
  if (abort()) { result.aborted = true; return result; }
  const uint8_t data[] = {42};
  if (!sink.write(data, sizeof(data))) { result.stopped = true; return result; }
  result.bytes = result.total = sizeof(data);
  if (sink.progress) sink.progress(result.bytes, result.total);
  result.complete = true; return result;
}
}
''',
        }
        for name, contents in headers.items():
            (tmp / name).write_text(contents)
        (tmp / "main.cpp").write_text('''#include "Arduino.h"
#include "network/HttpDownloader.h"
#include <cstdio>
std::map<std::string, std::string> files;
bool handleOpen = false, removedWhileOpen = false, failClose = false, replaced = false, beginOk = false;
bool responseComplete = true;
size_t responseBytes = 1;
FakeStorage Storage; Esp ESP;
int main() {
  files["book"] = "original";
  files["book.part"] = "stale";
  const auto result = HttpDownloader::postToFile("invalid", "body", "text/plain", "book");
  if (result != HttpDownloader::HTTP_ERROR || handleOpen || removedWhileOpen ||
      files.count("book.part") || files["book"] != "original") {
    std::fprintf(stderr, "begin failure: result=%d open=%d remove-open=%d part=%zu dest=%s\\n",
                 result, handleOpen, removedWhileOpen, files.count("book.part"), files["book"].c_str());
    return 1;
  }
  beginOk = true;
  failClose = true;
  const auto closeFailure = HttpDownloader::postToFile("url", "body", "text/plain", "book");
  if (closeFailure != HttpDownloader::FILE_ERROR || handleOpen || removedWhileOpen || replaced ||
      files.count("book.part") || files["book"] != "original") {
    std::fprintf(stderr, "close failure did not preserve original\\n");
    return 2;
  }
  failClose = false;
  responseComplete = false;
  const auto incomplete = HttpDownloader::postToFile("url", "body", "text/plain", "book");
  if (incomplete != HttpDownloader::HTTP_ERROR || handleOpen || replaced || files.count("book.part") ||
      files["book"] != "original") return 7;
  responseComplete = true;
  HttpDownloader::FetchOptions options;
  auto sink = [](const uint8_t*, size_t) { return true; };
  std::string formResponse;
  responseComplete = false;
  if (HttpDownloader::fetchUrl("url", sink, options)) return 8;
  if (HttpDownloader::postForm("url", "body", formResponse)) return 9;
  responseComplete = true;
  responseBytes = 4097;
  if (HttpDownloader::postForm("url", "body", formResponse)) return 10;
  responseBytes = 1;
  if (!HttpDownloader::fetchUrl("url", sink, options) ||
      !HttpDownloader::postForm("url", "body", formResponse)) return 11;
  for (bool post : {false, true}) {
    for (int mode = 0; mode < 6; ++mode) {
      bool flag = mode == 1 || mode == 3 || mode == 4;
      int checks = 0;
      auto abort = [&] { ++checks; return mode == 3 || mode == 5 || (mode == 0 && checks == 2); };
      const auto callback = mode == 4 ? HttpDownloader::AbortCallback{} : HttpDownloader::AbortCallback(abort);
      const auto result = post
          ? HttpDownloader::postToFile("url", "body", "text/plain", "book", nullptr, &flag, callback)
          : HttpDownloader::downloadToFile("url", "book", nullptr, &flag, "", "", {}, false, 0, callback);
      if (mode == 2) {
        if (result != HttpDownloader::FILE_ERROR || checks != 2 || !replaced) return 3;
      } else if (result != HttpDownloader::ABORTED || (mode == 0 && checks != 2) ||
                 (mode == 5 && checks != 1) || (flag && checks != 0) || replaced) {
        std::fprintf(stderr, "cancel failed post=%d mode=%d result=%d checks=%d\\n", post, mode, result, checks);
        return 4;
      }
      if (handleOpen || removedWhileOpen || files.count("book.part") || files["book"] != "original") {
        std::fprintf(stderr, "staging cleanup failed post=%d mode=%d\\n", post, mode);
        return 5;
      }
      replaced = false;
    }
    bool lastChunkCancelled = false;
    const auto progress = [&](size_t, size_t) { lastChunkCancelled = true; };
    const auto cancelledAtEnd = post
        ? HttpDownloader::postToFile("url", "body", "text/plain", "book", progress, &lastChunkCancelled)
        : HttpDownloader::downloadToFile("url", "book", progress, &lastChunkCancelled);
    if (cancelledAtEnd != HttpDownloader::ABORTED || replaced || handleOpen || files.count("book.part") ||
        files["book"] != "original") return 6;
  }
}
''')
        executable = tmp / "test"
        subprocess.run([
            "g++", "-std=c++17", '-DCROSSPOINT_VERSION="test"',
            "-I", str(tmp), "-I", str(ROOT / "src"),
            str(ROOT / "src/network/HttpDownloader.cpp"), str(tmp / "main.cpp"),
            "-o", str(executable),
        ], check=True)
        subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    test_post_begin_failure_cleans_staging_file()
