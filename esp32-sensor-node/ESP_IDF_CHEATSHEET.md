# ESP-IDF Cheat Sheet

Reusable terminal workflow for any ESP-IDF project on this machine. GUI build/flash buttons in the
VS Code ESP-IDF extension are unreliable (config gets silently reverted) — this terminal workflow
is what actually works.

## Setup (once per terminal session)

```bash
source ~/esp/esp-idf-v5.5/export.sh
cd /path/to/your/project
```

Only needs to be run once per terminal tab/window — sets `PATH`/`IDF_PATH` for that shell. A new
terminal needs it run again.

## Everyday commands

| Command | What it does |
|---|---|
| `idf.py build` | Compile only |
| `idf.py -p PORT flash` | Build (if needed) + flash to the board |
| `idf.py -p PORT monitor` | Open the live serial log (`Ctrl+]` to exit) |
| `idf.py -p PORT flash monitor` | Flash, then drop straight into the monitor — most-used command |
| `idf.py menuconfig` | Open the interactive config menu (`/` to search, `?` for help on a setting) |
| `idf.py set-target <chip>` | Set the target chip (e.g. `esp32s3`, `esp32`, `esp32c3`) — once per project, or after a target reset |
| `idf.py fullclean` | Delete `build/` if something's in a broken state |

Find the current serial port (changes after replugging the board — e.g. `usbmodem101` → `usbmodem1101`):

```bash
ls /dev/cu.usbmodem*
```

## Breakpoint debugging

Boards with built-in USB-Serial-JTAG (ESP32-S3, C3, C6, etc.) need no external debug probe — the
same USB-C cable used for flashing does full JTAG debugging.

**Terminal 1** — start the debug server:
```bash
source ~/esp/esp-idf-v5.5/export.sh
cd /path/to/your/project
idf.py -p PORT openocd
```

**Terminal 2** — attach GDB:
```bash
source ~/esp/esp-idf-v5.5/export.sh
cd /path/to/your/project
idf.py gdb
```

Useful GDB commands once attached: `break app_main`, `continue`, `next`, `step`, `print <var>`,
`backtrace`.

## Known gotchas (this machine specifically)

- `cmake` on `PATH` resolves to `/usr/local/bin/cmake` (x86_64-only, Intel-prefix Homebrew) unless
  `export.sh` has already put a native toolchain earlier in `PATH`. If a build ever fails with an
  `arm64`/`x86_64` `dlopen` mismatch, that's why — see the ESP-IDF v5.5 venv's own `cmake`
  (`pip install cmake` into `~/.espressif/python_env/idf5.5_py3.10_env` fixes it).
- Prefer the terminal workflow above over the VS Code extension's GUI buttons — `idf.py monitor`
  and the debug commands also need a real interactive terminal (VS Code's integrated terminal
  works fine; a sandboxed/non-interactive shell does not).
