# Logging

Logging is an easy way to get serial output over USB from your STM32 board (device) to your computer (host). It's useful for debugging to simply print what your code is doing instead of more invasive techniques like `gdb`. All you need is a USB-C connection.

## Background

Serial communication over USB uses the CDC (Communications Device Class). You'll see CDC mentioned a lot in code but think of it as one serial link between your board and your computer. The G473 MCUs that we're using for the 26-27 season support USB 2.0 full-speed (12Mbit/s). This is a considerable speedup from using UART at 115,200 bit/s for serial output prior to this monorepo.

In the current configuration, we get **2 CDC ports** from one USB connection. The 2nd port can be used however you like. One use case to consider is SLCAN (Serial CAN) for interfacing with the CAN bus over serial.

One last thing to keep in mind is the introduction of logging levels. Unlike standard `printf`, each LOG call requires you to specify a level: `L_ERROR`, `L_WARN`, `L_INFO`, or `L_DEBUG`. This prepends a colored prefix to your text and lets you enable/disable the logging levels you'd like to show.

| Level | Prefix in your terminal |
|---|---|
| `L_ERROR` | $\color{red}\texttt{[ERROR]}$ |
| `L_WARN` | $\color{orange}\texttt{[WARN]}$ |
| `L_INFO` | $\color{blue}\texttt{[INFO]}$ |
| `L_DEBUG` | $\color{gray}\texttt{[DEBUG]}$ |

## Quick start

Here's a minimal example of using logging to get you started. You can also refer to [`tests/Src/log_test.c`](../firmware/platform/tests/Src/log_test.c).

```c
#include "log.h"

#define CDC_LOGGING_PORT    0 // specify port # and use

StaticTask_t myTaskBuffer;
StackType_t myTaskStack[configMINIMAL_STACK_SIZE];

void MyTask(void* argument) {
    while (1) {
        LOG(CDC_LOGGING_PORT, L_INFO, "yipeeeee\n\r");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void) {
    HAL_Init();
    SystemClock_Config();

    log_init_t init = {
        .levels = LOG_BIT(L_ERROR) | LOG_BIT(L_WARN) | LOG_BIT(L_INFO),
        .board_name = "VCU",
        .port_names = {"Serial Logging", "SLCAN"},
    };
    // also inits USB and starts the USB poll task
    log_init(&init);

    // below the USB poll task's priority (tskIDLE_PRIORITY + 4)
    xTaskCreateStatic(MyTask, "MyTask", configMINIMAL_STACK_SIZE, NULL,
                      tskIDLE_PRIORITY + 2, myTaskStack, &myTaskBuffer);

    vTaskStartScheduler();
}
```

You need to include `log.h` to use its functionality. We've added block comments for the important functions in `log.h` so feel free to read those as an API reference.

The most involved step of this process is calling `log_init`. `log_init` takes in a struct of type `log_init_t`. It's important to know default behavior if a certain attribute isn't specified.

| Attribute | What it does | Default (left out or `0`/`NULL`) |
|---|---|---|
| `.levels` | Which levels print, OR'd together with `LOG_BIT()`. `LOG()` calls at other levels return `-1`. | All levels print |
| `.mute_prefix` | `true` drops the colored `[LEVEL]` prefix. | Prefix is shown |
| `.usb_poll_prio` | Priority of the USB poll task. Must be higher than any task that calls `LOG()`. | `tskIDLE_PRIORITY + 4` (`USB_POLL_PRIO_DEFAULT`) |
| `.board_name` | USB product name your computer sees. Also used in the `/dev` symlink. | `"Board"` |
| `.port_names` | Name of each CDC port, `{port 0, port 1}`. Also used in the `/dev` symlink. | `"Serial Log"`, `"SLCAN"` |

Any attribute you leave out of the initializer is zeroed, so it gets its default. At the very minimum we'd suggest specifying a board name and logging levels to enable.

Call `log_init` once, **after** `HAL_Init()` and `SystemClock_Config()` (USB needs its clock set up) and **before** `vTaskStartScheduler()`, so it finishes before any task calls `LOG()`.

TinyUSB (our USB middleware) uses a polling task that calls `tud_task` to process USB events. Keep every task that calls `LOG()` at a lower priority than `usb_poll_prio` (`tskIDLE_PRIORITY + 4` by default). Otherwise a busy logging task can starve the poll task, so USB transfers stall and your `LOG()` calls time out and drop messages.

The actual call to `LOG` is similar to `printf`, except for two additional parameters for the CDC port number and the logging level. The CDC port number in our case is one of `0` or `1` and should be defined as a macro for better readability.

## Viewing the output

**1. Reset the board.** After flashing code that uses logging, press RST. The board enumerates as one USB device with two serial ports.

**2. Attach it to WSL** (skip this on native Linux).

If you don't have `usbipd` yet, [install it here](https://learn.microsoft.com/en-us/windows/wsl/connect-usb).

In PowerShell, run `usbipd list` and find the device with two COM ports next to it:

![usbipd list showing the board](../assets/usbipd_list.png)

The first time, bind it from an **admin** PowerShell. `BUSID` is the first column of each device entry (`2-6` in the example above). This persists, so you only do it once per board:

```powershell
usbipd bind --busid <BUSID>
```

Then attach it (every time you replug):

```powershell
usbipd attach --wsl --busid <BUSID>
```

Tip: the **USBIP Connect** VS Code extension lets you attach and detach from your editor.

**3. Check WSL sees it.** `lsusb` should list `LHR <board_name>` (`LHR Board` if you didn't set one):

![lsusb showing LHR Board](../assets/lsusb_board.png)

**4. Open the port.** The dev shell auto-installs a udev rule (from [`firmware/platform/udev/`](../firmware/platform/udev/)) that names each port after your `log_init_t` config, in the form `/dev/<board_name>_<port_name>` (spaces become `_`). With the quick start config you get `/dev/VCU_Serial_Logging` and `/dev/VCU_SLCAN`:

```bash
ls -l /dev/VCU_*
picocom /dev/VCU_Serial_Logging     # quit with Ctrl-A Ctrl-X
```

These names stay the same no matter what order things are plugged in. The plain `/dev/ttyACM0`, `/dev/ttyACM1` devices still work too. If the named ports don't show up, run `direnv reload` in the repo.

**On macOS**, skip steps 2 and 3 (no `usbipd`, and click "Allow" if macOS asks to let the accessory connect). macOS has no udev, so the dev shell makes the same `<board_name>_<port_name>` links in `/dev`, pointing at macOS's own `/dev/cu.usbmodem*` names:

```bash
ls -l /dev/VCU_*
# VCU_Serial_Logging -> /dev/cu.usbmodem101
# VCU_SLCAN          -> /dev/cu.usbmodem103
picocom /dev/VCU_Serial_Logging
```

The links are made when the dev shell loads. Only root can write to `/dev`, so it asks for `sudo` when the links need updating and stays silent when they're already correct. Run `direnv reload` in the repo if:

- you plugged the board in after entering the repo
- you rebooted (macOS rebuilds `/dev`)
- you moved the board to a different USB port (macOS names ports by USB port)
- you changed `board_name` or `port_names`

Replugging into the same USB port keeps working without a reload.

No baud rate is needed over USB. Nothing prints until a terminal opens the port, since `LOG()` returns `-1` while nothing is connected.

Here's an example run of [`tests/Src/log_test.c`](../firmware/platform/tests/Src/log_test.c):

![picocom showing log_test output](../assets/picocom_log_test.png)

## Limits

- **Message size:** 511 bytes including the prefix. Longer messages are cut off. Override with `MAX_LOG_SIZE`.
- **Blocking:** `LOG()` waits if another task is logging to the same port or the host isn't reading fast enough. It gives up after about 100 ms for the port (`LOG_MTX_DELAY_TICKS`) and 250 ms for USB buffer space (`LOG_TX_TIMEOUT_TICKS`), then drops the whole message and returns `-1`. Nothing partial is ever sent.
- **Slow terminals cause drops.** Try to use serial applications that output directly to your terminal. PuTTY and other GUI clients read much more slowly than terminal-native clients like `picocom`.
- **Tasks per port:** each task gets a log buffer from a pool of 5 per port (`NUM_LOG_BUFFERS`). Beyond 5 tasks, tasks share buffers and wait on each other.
- **Formatting** uses nanoprintf, which supports floats, field width and precision.
