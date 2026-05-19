#include "bitmap_font.h"
#include "esp_heap_caps.h"

extern const uint8_t readerFontMapStart[] asm("_binary_data_reader_font_map_bin_start");
extern const uint8_t readerFontMapEnd[] asm("_binary_data_reader_font_map_bin_end");
extern const uint8_t readerFontGlyphsStart[] asm("_binary_data_reader_font_glyphs_bin_start");

BitmapFont ReaderFont;

bool BitmapFont::begin(const char *mapPath, const char *glyphPath) {
  sdFontReady_ = false;
  if (sdGlyphFile_) {
    sdGlyphFile_.close();
  }
  if (sdMap_) {
    free(sdMap_);
    sdMap_ = nullptr;
  }
  clearGlyphCache();
  sdGlyphCount_ = 0;

  File mapFile = SD.open(mapPath, FILE_READ);
  if (!mapFile) {
    return false;
  }
  size_t mapSize = mapFile.size();
  if (mapSize == 0 || mapSize % sizeof(uint32_t) != 0) {
    mapFile.close();
    return false;
  }
  sdMap_ = static_cast<uint32_t *>(malloc(mapSize));
  if (!sdMap_) {
    mapFile.close();
    return false;
  }
  if (mapFile.read(reinterpret_cast<uint8_t *>(sdMap_), mapSize) != static_cast<int>(mapSize)) {
    mapFile.close();
    free(sdMap_);
    sdMap_ = nullptr;
    return false;
  }
  mapFile.close();
  sdGlyphCount_ = mapSize / sizeof(uint32_t);

  sdGlyphFile_ = SD.open(glyphPath, FILE_READ);
  if (!sdGlyphFile_) {
    free(sdMap_);
    sdMap_ = nullptr;
    sdGlyphCount_ = 0;
    return false;
  }
  if (sdGlyphFile_.size() < static_cast<size_t>(sdGlyphCount_) * kGlyphBytes) {
    sdGlyphFile_.close();
    free(sdMap_);
    sdMap_ = nullptr;
    sdGlyphCount_ = 0;
    return false;
  }
  sdFontReady_ = true;
  initGlyphCache();
  return true;
}

int BitmapFont::advance(uint32_t codepoint) const {
  if (codepoint == ' ') return 10;
  if (codepoint >= 0x20 && codepoint < 0x7F) return 22;
  return kGlyphWidth;
}

int BitmapFont::textWidth(const String &text) const {
  int width = 0;
  int index = 0;
  while (index < text.length()) {
    width += advance(decodeUtf8(text, index));
  }
  return width;
}

void BitmapFont::drawCodepoint(M5Canvas &canvas, uint32_t codepoint, int x, int y) const {
  uint8_t sdGlyph[kGlyphBytes];
  int sdIndex = findSdGlyph(codepoint);
  if (sdIndex >= 0) {
    const uint8_t *cachedGlyph = findCachedGlyph(codepoint);
    if (cachedGlyph) {
      drawGlyph(canvas, cachedGlyph, x, y);
      return;
    }
  }
  if (sdIndex >= 0 && readSdGlyph(sdIndex, sdGlyph)) {
    storeCachedGlyph(codepoint, sdGlyph);
    drawGlyph(canvas, sdGlyph, x, y);
    return;
  }

  int glyphIndex = findEmbeddedGlyph(codepoint);
  if (glyphIndex < 0) {
    glyphIndex = findEmbeddedGlyph('?');
  }
  if (glyphIndex < 0) {
    canvas.drawRect(x + 2, y + 2, kGlyphWidth - 4, kGlyphHeight - 4, TFT_BLACK);
    return;
  }

  const uint8_t *glyph = readerFontGlyphsStart + glyphIndex * kGlyphBytes;
  drawGlyph(canvas, glyph, x, y);
}

void BitmapFont::drawGlyph(M5Canvas &canvas, const uint8_t *glyph, int x, int y) const {
  for (int row = 0; row < kGlyphHeight; ++row) {
    for (int col = 0; col < kGlyphWidth; ++col) {
      uint8_t packed = glyph[row * kGlyphStride + col / 2];
      uint8_t shift = (col % 2) ? 0 : 4;
      uint8_t alpha = (packed >> shift) & 0x0F;
      if (alpha) {
        uint8_t level = 255 - alpha * 17;
        canvas.drawPixel(x + col, y + row, canvas.color888(level, level, level));
      }
    }
  }
}

void BitmapFont::drawString(M5Canvas &canvas, const String &text, int x, int y) const {
  int cursor = x;
  int index = 0;
  while (index < text.length()) {
    uint32_t codepoint = decodeUtf8(text, index);
    drawCodepoint(canvas, codepoint, cursor, y);
    cursor += advance(codepoint);
  }
}

int BitmapFont::findGlyph(const uint32_t *map, int count, uint32_t codepoint) const {
  if (!map || count <= 0) {
    return -1;
  }
  int lo = 0;
  int hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t value = map[mid];
    if (value == codepoint) return mid;
    if (value < codepoint) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return -1;
}

int BitmapFont::findEmbeddedGlyph(uint32_t codepoint) const {
  const uint32_t *map = reinterpret_cast<const uint32_t *>(readerFontMapStart);
  int count = (readerFontMapEnd - readerFontMapStart) / sizeof(uint32_t);
  return findGlyph(map, count, codepoint);
}

int BitmapFont::findSdGlyph(uint32_t codepoint) const {
  if (!sdFontReady_) {
    return -1;
  }
  return findGlyph(sdMap_, sdGlyphCount_, codepoint);
}

bool BitmapFont::readSdGlyph(int glyphIndex, uint8_t *buffer) const {
  if (!sdFontReady_ || !sdGlyphFile_ || glyphIndex < 0) {
    return false;
  }
  uint32_t offset = static_cast<uint32_t>(glyphIndex) * kGlyphBytes;
  if (!sdGlyphFile_.seek(offset)) {
    return false;
  }
  return sdGlyphFile_.read(buffer, kGlyphBytes) == static_cast<int>(kGlyphBytes);
}

bool BitmapFont::initGlyphCache() {
  if (glyphCacheMeta_ && glyphCacheData_) {
    clearGlyphCache();
  }

  glyphCacheMeta_ = static_cast<GlyphCacheEntry *>(
      heap_caps_malloc(sizeof(GlyphCacheEntry) * kGlyphCacheEntries, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!glyphCacheMeta_) {
    glyphCacheMeta_ = static_cast<GlyphCacheEntry *>(malloc(sizeof(GlyphCacheEntry) * kGlyphCacheEntries));
  }

  glyphCacheData_ = static_cast<uint8_t *>(
      heap_caps_malloc(kGlyphBytes * kGlyphCacheEntries, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!glyphCacheData_) {
    glyphCacheData_ = static_cast<uint8_t *>(malloc(kGlyphBytes * kGlyphCacheEntries));
  }

  if (!glyphCacheMeta_ || !glyphCacheData_) {
    clearGlyphCache();
    return false;
  }

  for (int i = 0; i < kGlyphCacheEntries; ++i) {
    glyphCacheMeta_[i] = GlyphCacheEntry();
  }
  glyphCacheClock_ = 1;
  return true;
}

void BitmapFont::clearGlyphCache() {
  if (glyphCacheMeta_) {
    free(glyphCacheMeta_);
    glyphCacheMeta_ = nullptr;
  }
  if (glyphCacheData_) {
    free(glyphCacheData_);
    glyphCacheData_ = nullptr;
  }
  glyphCacheClock_ = 0;
}

const uint8_t *BitmapFont::findCachedGlyph(uint32_t codepoint) const {
  if (!glyphCacheMeta_ || !glyphCacheData_) {
    return nullptr;
  }

  int set = codepoint & (kGlyphCacheSets - 1);
  int base = set * kGlyphCacheWays;
  for (int way = 0; way < kGlyphCacheWays; ++way) {
    int index = base + way;
    GlyphCacheEntry &entry = glyphCacheMeta_[index];
    if (entry.valid && entry.codepoint == codepoint) {
      entry.stamp = ++glyphCacheClock_;
      return glyphCacheData_ + static_cast<size_t>(index) * kGlyphBytes;
    }
  }
  return nullptr;
}

void BitmapFont::storeCachedGlyph(uint32_t codepoint, const uint8_t *glyph) const {
  if (!glyphCacheMeta_ || !glyphCacheData_ || !glyph) {
    return;
  }

  int set = codepoint & (kGlyphCacheSets - 1);
  int base = set * kGlyphCacheWays;
  int victim = base;
  uint32_t oldestStamp = UINT32_MAX;
  for (int way = 0; way < kGlyphCacheWays; ++way) {
    int index = base + way;
    GlyphCacheEntry &entry = glyphCacheMeta_[index];
    if (!entry.valid) {
      victim = index;
      break;
    }
    if (entry.stamp < oldestStamp) {
      oldestStamp = entry.stamp;
      victim = index;
    }
  }

  GlyphCacheEntry &entry = glyphCacheMeta_[victim];
  entry.codepoint = codepoint;
  entry.stamp = ++glyphCacheClock_;
  entry.valid = true;
  memcpy(glyphCacheData_ + static_cast<size_t>(victim) * kGlyphBytes, glyph, kGlyphBytes);
}

uint32_t BitmapFont::decodeUtf8(const String &text, int &index) const {
  uint8_t first = static_cast<uint8_t>(text[index++]);
  if (first < 0x80) return first;
  if ((first & 0xE0) == 0xC0 && index < text.length()) {
    return ((first & 0x1F) << 6) | (static_cast<uint8_t>(text[index++]) & 0x3F);
  }
  if ((first & 0xF0) == 0xE0 && index + 1 < text.length()) {
    uint32_t cp = (first & 0x0F) << 12;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 6;
    cp |= static_cast<uint8_t>(text[index++]) & 0x3F;
    return cp;
  }
  if ((first & 0xF8) == 0xF0 && index + 2 < text.length()) {
    uint32_t cp = (first & 0x07) << 18;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 12;
    cp |= (static_cast<uint8_t>(text[index++]) & 0x3F) << 6;
    cp |= static_cast<uint8_t>(text[index++]) & 0x3F;
    return cp;
  }
  return '?';
}
