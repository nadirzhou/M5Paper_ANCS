# M5Paper TXT Reader

This is an isolated experimental firmware for the original M5Paper. It does
not share source files with the main firmware project.

## SD card layout

Put UTF-8 `.txt` files here:

```text
/books/
  example.txt
```

## Build

```powershell
cd C:\M5Paper\firmware_reader
pio run
pio run -t upload --upload-port COM12
```

## First milestone

- SD card library scan
- UTF-8 TXT page rendering
- Touch navigation
- Per-book progress saved in NVS
- Periodic full refresh

