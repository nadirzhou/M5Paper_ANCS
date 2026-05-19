# Serial Maintenance Protocol

The reader firmware exposes a simple line-oriented serial protocol over USB.

Default baud:

```text
460800
```

Commands are ASCII lines terminated by `\n`. Most commands require maintenance
mode. Send `MAINTAIN` first to open a 10-minute maintenance session.

## Always Available Commands

```text
PING
MAINTAIN
HELP
RENAME /old/path|/new/path
```

`RENAME` is intentionally available outside maintenance mode so automated book
title cleanup can run without opening the full maintenance window.

## Maintenance Commands

```text
SDINFO
LIST [path]
MKDIR /path
DELETE /path
FORMAT
WIPEBOOKS
PUT /books/name.txt size
```

## Upload Flow

1. Send:

   ```text
   PUT /books/example.txt 12345
   ```

2. Wait for:

   ```text
   READY PUT
   ```

3. Send exactly `12345` raw bytes.

4. The device responds:

   ```text
   OK PUT 12345
   ```

If the transfer stalls for more than 15 seconds, the partial file is removed and
the device returns `ERR PUT_TIMEOUT`.

## Formatting

`FORMAT` deletes children from `/`, recreates `/books`, and rescans the library.
It is a logical file deletion format, not a low-level FAT reformat.

`WIPEBOOKS` deletes only `/books` contents and recreates `/books`.

## Paths

Accepted paths:

- must start with `/`,
- must not contain `..`,
- must not contain backslashes.

## Notes

The default boot maintenance window is disabled in `ReaderApp` to avoid startup
latency. Use `MAINTAIN` from Codex or another serial client when maintenance is
needed.
