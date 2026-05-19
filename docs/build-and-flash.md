# Build and Flash

The reader firmware is a PlatformIO project in `firmware_reader/`.

## Build

From PowerShell:

```powershell
cd C:\M5Paper\firmware_reader
C:\Users\yimingzhou\.platformio\penv\Scripts\platformio.exe run -e m5paper_reader
```

Expected result:

```text
[SUCCESS]
```

The project depends on:

- `m5stack/M5Unified`
- `m5stack/M5GFX`
- ESP32 Arduino framework

## Flash

The usual local port is `COM12`.

```powershell
$env:PYTHONIOENCODING='utf-8'; C:\Users\yimingzhou\.platformio\penv\Scripts\python.exe -m esptool --chip esp32 --port COM12 --baud 460800 --before default-reset --after hard-reset write-flash -z --flash-mode dio --flash-freq 80m --flash-size 16MB 0x1000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\bootloader.bin 0x8000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\partitions.bin 0xe000 C:\Users\yimingzhou\.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin 0x10000 C:\M5Paper\firmware_reader\.pio\build\m5paper_reader\firmware.bin
```

If high-speed flashing fails, retry with:

```text
--baud 115200
```

## Local Config

`firmware_reader/include/reader_config.example.h` contains defaults for:

- firmware version
- SD card pins
- `/books` directory
- refresh-related constants

Private local overrides should go in `firmware_reader/include/reader_config.h`.
That file is ignored by git.

## Generated Assets

The firmware embeds a compact fallback font from:

- `firmware_reader/data/reader_font_map.bin`
- `firmware_reader/data/reader_font_glyphs.bin`

Those generated binaries are ignored by git. The full Chinese font used at
runtime should be placed on the SD card under `/fonts`; see `docs/fonts.md`.

`firmware_reader/data/experience_book.txt` is also ignored and should not be
committed.
