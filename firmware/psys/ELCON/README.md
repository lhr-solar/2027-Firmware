# ElconChargerInterface

Firmware for the charger interface board, controls the ELCON charger.

**MCU:** STM32G473CET6 (LQFP48)

**KiCad:** [lhr-solar/PS-ChargerInterfacePCB (27-RevA)](https://github.com/lhr-solar/PS-ChargerInterfacePCB/tree/27-RevA)

## Folders

| Folder                          | Contents                                                                                    |
| ------------------------------- | ------------------------------------------------------------------------------------------- |
| `config/`                       | Pin and peripheral definitions for this board (`pinDefs.h`)                                 |
| `core/`                         | Board production code, `core/Src/app.c`                                                     |
| `drivers/`                      | Board-specific drivers, always linked in                                                    |
| `drivers/Src/ChargerLEDs.c`     | Driver for the status, debug and RGB LEDs                                                   |
| `tests/`                        | One `main()` per file; each builds with `make TEST=<name>`. Omit `_test` from the file name |
| `tests/Src/Elcon_blinky_test.c` | Cycles through every LED in `ChargerLEDs` one at a time (`make TEST=Elcon_blinky`)          |
