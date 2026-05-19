# SD Card Layout

The reader expects books and full font assets on the SD card.

```text
/
  books/
    example.txt
  fonts/
    reader_font_map.bin
    reader_font_glyphs.bin
```

## Books

Rules:

- Put regular books under `/books`.
- Use UTF-8 encoded `.txt` files.
- Files are scanned non-recursively.
- The current maximum library size is 48 books.
- Long titles are shown on one line with an ellipsis.

The firmware stores progress by hashing the book path. Renaming a book creates a
new progress key.

## Fonts

For good Chinese coverage, copy the full generated font files to:

```text
/fonts/reader_font_map.bin
/fonts/reader_font_glyphs.bin
```

The firmware still embeds a smaller fallback font in flash so it can render
basic UI text if the SD font is unavailable.

## Formatting and Import

The device exposes a serial maintenance protocol that can:

- format the SD card contents logically by deleting files,
- create directories,
- upload files,
- rename books,
- list files.

This is not USB mass storage. The M5Paper does not currently expose the SD card
as a drag-and-drop disk through this firmware.

See `docs/serial-maintenance.md` for command details.
