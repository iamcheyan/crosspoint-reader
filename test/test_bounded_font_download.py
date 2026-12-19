"""Exercise the production download sink's optional byte budget and staging."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'src/network/HttpDownloader.cpp').read_text()
header = (ROOT / 'src/network/HttpDownloader.h').read_text()
assert 'size_t maxBytes = 0' in header, 'Small font previews require an optional strict download byte budget'
start = source.index('HttpDownloader::DownloadError HttpDownloader::downloadToFile(')
opening = source.index('{', start)
depth = 0
for end in range(opening, len(source)):
    if source[end] == '{': depth += 1
    elif source[end] == '}':
        depth -= 1
        if depth == 0: break
method = source[start:end + 1]
harness = r'''
#include <cassert>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#define LOG_DBG(...) ((void)0)
#define LOG_ERR(...) ((void)0)
std::vector<uint8_t> staging, published{42};
std::vector<size_t> chunks;
int rewindBefore=-1;
bool failClose=false;
struct HalFile {
  bool opened=false;
  size_t write(const uint8_t* data,size_t len) { staging.insert(staging.end(),data,data+len);return len; }
  bool close() { opened=false;return !failClose; }
  bool isOpen() const { return opened; }
};
struct StorageMock {
  bool remove(const char*) { staging.clear();return true; }
  bool openFileForWrite(const char*,const char*,HalFile& file) { staging.clear();file.opened=true;return true; }
  bool replaceFile(const char*,const char*) { published=staging;staging.clear();return true; }
} Storage;
namespace freeink {
struct SecureHttpClient {
  std::string getCombinedHeader(const char*) { return ""; }
  int getStatus() { return 200; }
};
struct FetchSink {
  std::function<bool(const uint8_t*,size_t)> write;
  std::function<bool()> rewind;
  std::function<void(size_t,size_t)> progress;
};
}
std::string g_lastContentDisposition;
struct HttpDownloader {
  using ProgressCallback=std::function<void(size_t,size_t)>;
  using AbortCallback=std::function<bool()>;
  using Header=std::pair<std::string,std::string>;
  enum DownloadError { OK, HTTP_ERROR, FILE_ERROR, ABORTED, UNAUTHORIZED };
  static DownloadError downloadToFile(const std::string&,const std::string&,ProgressCallback=nullptr,
      const bool* =nullptr,const std::string& ="",const std::string& ="",const std::vector<Header>& ={},
      bool=false,size_t maxBytes=0,AbortCallback shouldAbort=nullptr);
};
HttpDownloader::DownloadError runGetSecure(const std::string&,const std::string&,const std::string&,
    const std::vector<HttpDownloader::Header>&,freeink::FetchSink& sink,const bool*,size_t* downloaded,
    bool,freeink::SecureHttpClient**,const HttpDownloader::AbortCallback&) {
  *downloaded=0;
  for (size_t i=0;i<chunks.size();i++) {
    if (static_cast<int>(i)==rewindBefore) { assert(sink.rewind());*downloaded=0; }
    std::vector<uint8_t> data(chunks[i],7);
    if (!sink.write(data.data(),data.size())) return HttpDownloader::FILE_ERROR;
    *downloaded+=data.size();
  }
  return HttpDownloader::OK;
}
'''+method+r'''
int main() {
  chunks={3,4};
  assert(HttpDownloader::downloadToFile("url","dest",nullptr,nullptr,"","",{},false,8)==HttpDownloader::OK);
  assert(published.size()==7);
  published={42};chunks={5,4};
  assert(HttpDownloader::downloadToFile("url","dest",nullptr,nullptr,"","",{},false,8)==HttpDownloader::FILE_ERROR);
  assert(published==std::vector<uint8_t>{42} && staging.empty());
  chunks={5,4,4};rewindBefore=1;
  assert(HttpDownloader::downloadToFile("url","dest",nullptr,nullptr,"","",{},false,8)==HttpDownloader::OK);
  assert(published.size()==8);
  chunks={5,4};rewindBefore=-1;
  assert(HttpDownloader::downloadToFile("url","dest")==HttpDownloader::OK);
  assert(published.size()==9);
  published={42};chunks={3};failClose=true;
  assert(HttpDownloader::downloadToFile("url","dest")==HttpDownloader::FILE_ERROR);
  assert(published==std::vector<uint8_t>{42} && staging.empty());
}
'''
with tempfile.TemporaryDirectory(prefix='font-download-budget-') as directory:
    cpp=Path(directory)/'download.cpp'
    binary=Path(directory)/'download'
    cpp.write_text(harness)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-Wall','-Wextra','-Werror',str(cpp),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: bounded preview sink, no partial publication, rewind and legacy unlimited downloads')
