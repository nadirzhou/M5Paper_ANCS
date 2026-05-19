# M5Paper TXT Reader Overview

This branch contains a standalone TXT reader firmware for the original M5Paper.
It is intentionally isolated from the main firmware under `firmware/`.

## Current Scope

- Reads UTF-8 `.txt` books from the SD card.
- Uses `/books` as the library directory.
- Stores per-book reading progress in ESP32 NVS.
- Restores the last open book after deep-sleep wake.
- Uses physical buttons only; touch navigation is disabled.
- Shows a minimal literary UI with side-mounted device status.
- Reads temperature, humidity, and battery state when available.
- Uses an external SD font for broad Chinese coverage.
- Uses an in-memory glyph cache to reduce slow SD font reads.

## Controls

- `G37`: previous page in reading mode, previous item in library mode.
- `G39`: next page in reading mode, next item in library mode.
- `G38`: open selected book, or return from reading to library.
- Long press `G38`: enter deep sleep.
- Long press `G38` again: wake the device.

## Rendering Path

The reader draws a full page into an `M5Canvas`, then pushes the canvas to the
EPD display using `epd_quality`.

Important pieces:

- `BookStorage`: scans `/books`, opens files, stores progress.
- `TextLayout`: reads UTF-8 glyphs, wraps lines, and records page offsets.
- `BitmapFont`: renders 4-bit glyph bitmaps and caches SD glyphs in memory.
- `ReaderUi`: draws the library, reading shell, ellipsized titles, and edge
  status.
- `DeviceStatus`: reads SHT sensor and battery information.
- `SerialMaintenance`: exposes SD-card maintenance commands over USB serial.

`epd_fast` and `epd_text` were tested for page turning. They reduced visual
quality but did not noticeably improve the perceived page-turn speed, so the
firmware currently keeps `epd_quality`.

## Performance Notes

The main confirmed bottleneck was random SD access for font glyphs. The current
solution is a 1024-entry set-associative glyph cache in `BitmapFont`.

The page text cache in `ReaderApp` stores already-laid-out lines for the current
and next page. It is not the primary performance win, but it is small and useful
for avoiding repeated layout work.

If page turns become slow again, inspect in this order:

1. Whether `/fonts/reader_font_map.bin` and `/fonts/reader_font_glyphs.bin`
   exist and match the current glyph format.
2. Whether the glyph cache is being initialized successfully.
3. Whether CPU frequency is being raised during page drawing.
4. Whether additional blocking work was added after `pushSprite`.
5. Whether EPD refresh itself is the remaining physical limit.

## Power Notes

The firmware disables Wi-Fi, Bluetooth, touch, IMU, microphone, and speaker for
reader use. It lowers CPU frequency after drawing and uses light sleep while
idle. Long-pressing `G38` enters deep sleep.
