"""Run the actual multipart font handler against a small in-memory storage mock."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/network/CrossPointWebServer.cpp').read_text()
handler = source[source.index('void CrossPointWebServer::handleFontUploadData()'):source.index('\nvoid CrossPointWebServer::handleFontUpload()')]
prefix = r'''
#include <algorithm>
#include <cassert>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
using std::size_t;
#define LOG_ERR(...) ((void)0)
#define LOG_DBG(...) ((void)0)
constexpr int O_WRONLY=1, O_CREAT=2, O_EXCL=4;
constexpr int UPLOAD_FILE_START=0, UPLOAD_FILE_WRITE=1, UPLOAD_FILE_END=2, UPLOAD_FILE_ABORTED=3;
struct String : std::string {
  using std::string::string;
  String(const std::string& s):std::string(s) {}
  void replace(char a,char b) { std::replace(begin(),end(),a,b); }
};
struct HTTPUpload { int status=0; String filename; uint8_t* buf=nullptr; size_t currentSize=0; };
struct Server { HTTPUpload part; String family="Family"; HTTPUpload& upload(){return part;} String arg(const char*){return family;} };
struct StorageMock;
struct HalFile {
  std::string path; bool opened=false;
  size_t write(const uint8_t*, size_t);
  bool isOpen(){return opened;} void close(){opened=false;} operator bool() const {return opened;}
};
struct StorageMock {
  std::map<std::string,std::string> files; bool failWrite=false;
  HalFile open(const char* p,int flags) { assert(flags==(O_WRONLY|O_CREAT|O_EXCL)); if(files.count(p)) return {}; files[p]=""; HalFile f; f.path=p; f.opened=true; return f; }
  bool remove(const char* p){return files.erase(p);}
} Storage;
size_t HalFile::write(const uint8_t* p,size_t n) { if(Storage.failWrite) return 0; Storage.files[path].append((const char*)p,n); return n; }
struct SdCardFontRegistry { SdCardFontRegistry& registry(){return *this;} static const char* findFamilyRoot(const char*){return "/fonts";} static const char* defaultWriteRoot(){return "/fonts";} };
struct FontInstaller {
  FontInstaller(SdCardFontRegistry&) {}
  static bool isValidFamilyName(const char* s){return std::string(s)=="Family";}
  static bool safe(const char* s,const char* ext){std::string n(s); return n.size()>strlen(ext) && n.ends_with(ext) && n.find_first_of("/\\") == n.npos && n.find("..") == n.npos;}
  static bool isValidVectorFontFilename(const char* s){return safe(s,".ttf") || safe(s,".otf");}
  static bool isValidCpfontFilename(const char* s){return safe(s,".cpfont");}
  bool ensureFamilyDir(const char*){return true;}
  static void buildFontPath(const char* family,const char* name,char* out,size_t n){snprintf(out,n,"/fonts/%s/%s",family,name);}
};
struct HalMemory { struct Heap { size_t totalBytes; }; static Heap getPsramHeap(){return {0};} };
template<class T> std::unique_ptr<T> makeUniqueNoThrow(size_t n){return std::unique_ptr<T>(new uint8_t[n]);}
struct FontUploadState { static constexpr size_t BUFFER_SIZE=16; HalFile file; std::string familyName,filePath; bool valid=false,magicChecked=false,isVector=false; size_t bytesWritten=0,bufferPos=0; std::unique_ptr<uint8_t[]> buffer; };
void resetTaskWatchdogIfSubscribed() {}
struct CrossPointWebServer { Server* server; FontUploadState fontUpload; SdCardFontRegistry sdFontSystem; bool dropUploadIfCancelled(){return false;} void handleFontUploadData(); };
'''
suffix = r'''
int main() {
  Server server; CrossPointWebServer web{&server, {}, {}}; auto& p=server.part;
  auto start=[&](const char* name){p.filename=name;p.status=UPLOAD_FILE_START;web.handleFontUploadData();};
  auto finish=[&](int status){p.status=status;web.handleFontUploadData();};
  auto write=[&](const char* data,size_t n){p.buf=(uint8_t*)data;p.currentSize=n;p.status=UPLOAD_FILE_WRITE;web.handleFontUploadData();};
  const std::string path="/fonts/Family/font.cpfont";
  Storage.files[path]="original";
  start("font.cpfont"); assert(!web.fontUpload.valid); finish(UPLOAD_FILE_ABORTED); assert(Storage.files[path]=="original");
  start("font.cpfont"); finish(UPLOAD_FILE_END); assert(Storage.files[path]=="original");
  start("../font.cpfont"); finish(UPLOAD_FILE_ABORTED); assert(Storage.files[path]=="original");
  start("new.cpfont"); assert(web.fontUpload.valid); write("CPFONT\0\0data",12); finish(UPLOAD_FILE_END); assert(web.fontUpload.valid); assert(Storage.files["/fonts/Family/new.cpfont"].size()==12);
  start("bad.cpfont"); write("BADMAGIC",8); finish(UPLOAD_FILE_END); assert(!Storage.files.count("/fonts/Family/bad.cpfont"));
  start("abort.cpfont"); finish(UPLOAD_FILE_ABORTED); assert(!Storage.files.count("/fonts/Family/abort.cpfont"));
  Storage.failWrite=true; start("fail.cpfont"); write("CPFONT\0\012345678",16); finish(UPLOAD_FILE_END); assert(!Storage.files.count("/fonts/Family/fail.cpfont"));
  start((std::string(120,'x')+".cpfont").c_str()); assert(!web.fontUpload.valid); finish(UPLOAD_FILE_ABORTED); assert(Storage.files[path]=="original");
}
'''
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / 'test.cpp'
    binary = Path(directory) / 'test'
    cpp.write_text(prefix + handler + suffix)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('PASS: existing, new, invalid path/magic, abort, write failure and long path')
