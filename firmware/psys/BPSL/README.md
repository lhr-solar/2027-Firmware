# Battery Protection System Leader

The leader board of the Battery Protection System (BPS), which monitors the high-voltage battery pack and protects it.

**MCU:** STM32G473VET6 (LQFP100)

**KiCad:** [lhr-solar/PS-BPSLeader](https://github.com/lhr-solar/PS-BPSLeader)

## Folders

| Folder | Contents |
|---|---|
| `config/` | Pin and peripheral definitions for this board (`pinDefs.h`) |
| `core/` | Board production code, `core/Src/app.c` |
| `core/Src/common.c` | Board-wide clock setup and software error handling |
| `drivers/` | Board-specific drivers, always linked in |
| `drivers/Src/StatusLEDs.c` | Driver for the RGB heartbeat LED |
| `drivers/Src/BQ79616_balance.c` | Manual cell balancing on the BQ79616s, on top of the BQ79616 driver |
| `tests/` | One `main()` per file; each builds with `make TEST=<name>`. Omit `_test` from the file name |
| `tests/Src/blinky_test.c` | Tests that each color of the RGB LED works by cycling through all three (`make TEST=blinky`) |
| `tests/Src/cb_test.c` | Balances cells 1, 3, 5, 7 of one BQ79616 in back-to-back 60 s cycles, forever, for heat characterization; status over USB serial (`make TEST=cb`) |
