# Wheels Sensor Board

<!-- one or two sentences: what this board does -->

**MCU:** STM32G473CET6 (LQFP48)

**KiCad:** <!-- link to the schematic/PCB project -->

## Folders

| Folder | Contents |
|---|---|
| `config/` | Pin and peripheral definitions for this board (`pinDefs.h`) |
| `core/` | Board production code, `core/Src/app.c` |
| `drivers/` | Board-specific drivers, always linked in |
| `tests/` | One `main()` per file; each builds with `make TEST=<name>`. Omit `_test` from the file name |
