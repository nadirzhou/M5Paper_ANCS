# Fonts

The reader uses a custom bitmap font format:

- map file: little-endian `uint32_t` Unicode codepoints.
- glyph file: fixed-size 4-bit grayscale glyphs.
- current glyph size: 29 x 40 pixels.
- current stride: 15 bytes per row.
- current glyph byte size: 600 bytes.

## Runtime Files

Embedded fallback font:

```text
firmware_reader/data/reader_font_map.bin
firmware_reader/data/reader_font_glyphs.bin
```

Full SD font:

```text
/fonts/reader_font_map.bin
/fonts/reader_font_glyphs.bin
```

The full SD font is used first. If a glyph is missing or the SD font is not
available, the firmware falls back to the embedded font. If that also fails, it
draws a box.

## Generate Font Files

Use:

```powershell
cd C:\M5Paper\firmware_reader
python tools\generate_reader_font.py --full-gb2312 --output-dir sd_font_full
```

Then copy:

```text
sd_font_full/reader_font_map.bin
sd_font_full/reader_font_glyphs.bin
```

to the SD card:

```text
/fonts/reader_font_map.bin
/fonts/reader_font_glyphs.bin
```

The script currently expects a local font at:

```text
C:\Windows\Fonts\NotoSerifSC-VF.ttf
```

If that font is missing, install it or update `FONT_PATH` in the script.

## Glyph Cache

`BitmapFont` keeps a 1024-entry RAM/PSRAM cache for glyphs loaded from SD:

- 256 sets.
- 4 ways per set.
- approximate glyph data memory: 600 KB.

This cache is important. It avoids repeated SD `seek/read` calls for common
Chinese characters and noticeably improves page-turn latency.

Do not remove it just because the page text cache also exists; they solve
different problems:

- page text cache: avoids repeated line layout.
- glyph cache: avoids repeated SD font reads.
