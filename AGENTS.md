# Repository Guide for Agents

This repository contains the original M5Paper firmware plus an isolated TXT
reader experiment under `firmware_reader/`.

## Project Boundaries

- `firmware/` is the original/main firmware area. Do not change it while working
  on the TXT reader unless the user explicitly asks.
- `firmware_reader/` is the standalone PlatformIO project for the M5Paper TXT
  reader.
- Keep generated binaries, SD-card contents, book downloads, and flash backups
  out of git. The current ignore list intentionally excludes:
  - `firmware_reader/.pio/`
  - `firmware_reader/data/*.bin`
  - `firmware_reader/data/experience_book.txt`
  - `firmware_reader/sd_font_full/`
  - `firmware_reader/backups/`
  - `tmp_literature_books*/`

## Hardware Assumptions

- Device: original M5Paper.
- Usual serial port in this workspace: `COM12`.
- Serial baud used by the reader firmware: `460800`.
- SD card layout: UTF-8 TXT files live in `/books`.
- Full external font files live on the SD card at:
  - `/fonts/reader_font_map.bin`
  - `/fonts/reader_font_glyphs.bin`

## Build and Flash

Use PowerShell from `C:\M5Paper\firmware_reader`:

```powershell
C:\Users\yimingzhou\.platformio\penv\Scripts\platformio.exe run -e m5paper_reader
```

Preferred direct flash command:

```powershell
$env:PYTHONIOENCODING='utf-8'; C:\Users\yimingzhou\.platformio\penv\Scripts\python.exe -m esptool --chip esp32 --port COM12 --baud 460800 --before default-reset --after hard-reset write-flash -z --flash-mode dio --flash-freq 80m --flash-size 16MB 0x1000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\bootloader.bin 0x8000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\partitions.bin 0xe000 C:\Users\yimingzhou\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin 0x10000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\firmware.bin
```

If 460800 is unreliable, retry at 115200.

## Reader Behavior

- G37: previous page / library selection up.
- G39: next page / library selection down.
- G38 short press: open selected book / return to library.
- G38 long press: deep sleep; wake is also G38.
- Touch navigation is intentionally disabled.
- Wi-Fi, Bluetooth, IMU, mic, and speaker are disabled in reader firmware.
- The CPU runs lower when idle and is raised during drawing.
- Rendering uses `epd_quality`; fast EPD modes were tested and did not improve
  perceived speed enough to justify lower quality.
- Page progress is stored per book in NVS.
- A PSRAM/RAM glyph cache is important for speed. Avoid removing it unless
  replacing it with an equal or better cache.

## Serial Maintenance

The startup maintenance window is intentionally disabled. Commands that need
maintenance mode require sending `MAINTAIN` first. `PING` and `RENAME` are
allowed outside the maintenance window.

Supported commands include:

- `PING`
- `MAINTAIN`
- `HELP`
- `SDINFO`
- `LIST [path]`
- `MKDIR /path`
- `DELETE /path`
- `RENAME /old/path|/new/path`
- `FORMAT`
- `WIPEBOOKS`
- `PUT /books/name.txt size`

See `docs/serial-maintenance.md` for protocol notes.

## Documentation Map

- `docs/reader-overview.md`: architecture and current behavior.
- `docs/build-and-flash.md`: build, flash, and local asset notes.
- `docs/sd-card.md`: SD card layout, books, fonts, and import rules.
- `docs/fonts.md`: font generation and glyph-cache notes.
- `docs/serial-maintenance.md`: serial maintenance protocol.

## Working Style

- Prefer small, hardware-testable changes.
- When changing performance-sensitive code, keep a clear rollback path.
- Run `platformio run -e m5paper_reader` before committing firmware changes.
- Do not commit copyrighted book text, downloaded book repositories, or private
  local config.
