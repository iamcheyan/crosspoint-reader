"""Compile the bounded preview drawing adapter against deterministic HAL stubs."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'src/components/FontPreview.cpp'
assert SOURCE.exists(), 'A bounded actual-font preview drawing adapter is required'
HAL=r'''
#pragma once
#include <cstddef>
inline int closed=0;
struct HalFile { size_t fileSize() const { return 100; } void close() { ++closed; } };
struct StorageMock { bool openFileForRead(const char*,const char*,HalFile&) { return true; } };
inline StorageMock Storage;
'''
BMP=r'''
#pragma once
#include <HalStorage.h>
#include <cstdint>
inline int imageWidth=8,imageHeight=4,imageBpp=1,failRow=-1,rowsRead=0;
enum class BmpReaderError { Ok, ShortReadRow };
struct Bitmap {
  Bitmap(HalFile&,bool) {}
  BmpReaderError parseHeaders() { return BmpReaderError::Ok; }
  int getWidth() const { return imageWidth; }
  int getHeight() const { return imageHeight; }
  int getRowBytes() const { return ((imageWidth+31)/32)*4; }
  bool is1Bit() const { return imageBpp==1; }
  BmpReaderError readRowGray(int y,uint8_t* gray,uint8_t*) const {
    ++rowsRead;
    if (y==failRow) return BmpReaderError::ShortReadRow;
    for(int x=0;x<imageWidth;x++) gray[x]=(x==y)?0:255;
    return BmpReaderError::Ok;
  }
};
'''
GFX=r'''
#pragma once
#include <algorithm>
#include <vector>
struct GfxRenderer {
  mutable std::vector<int> pixels=std::vector<int>(10000,0);
  mutable int polarity=0;
  void fillRect(int x,int y,int w,int h,bool black) const {
    for(int yy=y;yy<y+h;yy++)for(int xx=x;xx<x+w;xx++) pixels[yy*100+xx]=black;
  }
  void drawPixel(int x,int y,bool black) const { pixels[y*100+x]=black; }
  void preserveImagePolarity(int,int,int,int) const { ++polarity; }
};
'''
MAIN=r'''
#include <FontPreview.h>
#include <GfxRenderer.h>
#include <cassert>
#include <numeric>
int main() {
  FontPreview preview;
  GfxRenderer renderer;
  assert(preview.draw(renderer,"font.bmp",0,0,8,4));
  assert(rowsRead==4 && closed==1 && renderer.polarity==1);
  assert(std::accumulate(renderer.pixels.begin(),renderer.pixels.end(),0)==4);
  renderer.pixels.assign(10000,0);rowsRead=0;
  assert(preview.draw(renderer,"font.bmp",0,0,4,2));
  assert(rowsRead==2);
  assert(std::accumulate(renderer.pixels.begin(),renderer.pixels.end(),0)==2);
  imageWidth=FontPreview::MAX_PREVIEW_WIDTH+1;rowsRead=0;
  assert(!preview.draw(renderer,"font.bmp",0,0,8,4) && rowsRead==0);
  imageWidth=8;imageBpp=24;
  assert(!preview.draw(renderer,"font.bmp",0,0,8,4));
  imageBpp=1;failRow=1;renderer.pixels.assign(10000,0);
  assert(!preview.draw(renderer,"font.bmp",0,0,8,4));
  assert(std::accumulate(renderer.pixels.begin(),renderer.pixels.end(),0)==0);
  assert(!preview.draw(renderer,"font.bmp",0,0,0,4));
}
'''
with tempfile.TemporaryDirectory(prefix='font-preview-draw-') as directory:
    tmp=Path(directory)
    for name,content in [('HalStorage.h',HAL),('Bitmap.h',BMP),('GfxRenderer.h',GFX),('main.cpp',MAIN)]:
        (tmp/name).write_text(content)
    binary=tmp/'draw'
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-Wall','-Wextra','-Werror',f'-I{tmp}',f'-I{ROOT / "src/components"}',str(SOURCE),str(tmp/'main.cpp'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: bounded preview rows, scaling, invalid dimensions/format, short reads and closure')
