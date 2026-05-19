# M5Paper TXT Reader

This is an isolated experimental TXT reader firmware for the original M5Paper.
It does not share source files with the main firmware project.

The reader is SD-card first: regular books live on the card, progress is saved
per book, and a full external Chinese bitmap font can be loaded from `/fonts`.

## SD card layout

Put UTF-8 `.txt` files and full font assets here:

```text
/
  books/
    example.txt
  fonts/
    reader_font_map.bin
    reader_font_glyphs.bin
```

## Build

```powershell
cd C:\M5Paper\firmware_reader
C:\Users\yimingzhou\.platformio\penv\Scripts\platformio.exe run -e m5paper_reader
```

## Controls

- G37: previous page / library selection up.
- G39: next page / library selection down.
- G38: open selected book / return to library.
- Long press G38: deep sleep; press G38 again to wake.

Touch navigation is intentionally disabled.

## Docs

- `docs/reader-overview.md`
- `docs/build-and-flash.md`
- `docs/sd-card.md`
- `docs/fonts.md`
- `docs/serial-maintenance.md`
