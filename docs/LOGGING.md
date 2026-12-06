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

#define BOARD_NAME      "VCU"
// assign macros to CDC ports
#define CDC_LOG_NAME    "Serial Logging"
#define CDC_LOG_PORT    0
#define CDC_SLCAN_NAME  "SLCAN"
#define CDC_SLCAN_PORT  1

StaticTask_t myTaskBuffer;
StackType_t myTaskStack[configMINIMAL_STACK_SIZE];

void MyTask(void* argument) {
    while (1) {
        LOG(CDC_LOG_PORT, L_INFO, "yipeeeee\n\r");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void) {
    HAL_Init();
    SystemClock_Config();

    log_init_t init = {
        .levels = LOG_BIT(L_ERROR) | LOG_BIT(L_WARN) | LOG_BIT(L_INFO),
        .board_name = BOARD_NAME,
        .port_names = {CDC_LOG_NAME, CDC_SLCAN_NAME},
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
| `.board_name` | USB product name your computer sees. Also used in the `/dev` port name. | `"Board"` |
| `.port_names` | Name of each CDC port, `{port 0, port 1}`. Also used in the `/dev` port name. | `"Serial Log"`, `"SLCAN"` |

Any attribute you leave out of the initializer is zeroed, so it gets its default. At the very minimum we'd suggest specifying a board name and logging levels to enable.

Call `log_init` once, **after** `HAL_Init()` and `SystemClock_Config()` (USB needs its clock set up) and **before** `vTaskStartScheduler()`, so it finishes before any task calls `LOG()`.

TinyUSB (our USB middleware) uses a polling task that calls `tud_task` to process USB events. Keep every task that calls `LOG()` at a lower priority than `usb_poll_prio` (`tskIDLE_PRIORITY + 4` by default). Otherwise a busy logging task can starve the poll task, so USB transfers stall and your `LOG()` calls time out and drop messages.

The actual call to `LOG` is similar to `printf`, except for two additional parameters for the CDC port number and the logging level. The CDC port number in our case is one of `0` or `1` and should be defined as a macro for better readability.

## Viewing the output

**1. Reset the board.** After flashing code that uses logging, press RST. The board enumerates as one USB device with two serial ports.

**2. WSL only: install `usbipd`.** WSL can't see USB devices on its own, so `usbipd` passes them through from Windows. If you don't have it yet, [install it here](https://learn.microsoft.com/en-us/windows/wsl/connect-usb).

That's all you need to do. You don't run any `usbipd` commands yourself, because the dev shell handles it:

- The first time it loads, Windows shows an admin (UAC) prompt. Approve it once, and LHR boards are allowed to attach to WSL from then on.
- Every time it loads, it makes sure a background process is running that attaches any LHR board to WSL as soon as you plug it in, on any USB port. It also re-attaches the board after every reset or replug. The process keeps running until you reboot or run `wsl --shutdown`, and the next shell load starts it again.

**3. Check WSL sees it.** `lsusb` should list `LHR <board_name>` (`LHR Board` if you didn't set one):

![lsusb showing LHR Board](../assets/lsusb_board.png)

**4. Open the port.** The dev shell names each port after your `log_init_t` config, as `<board_name>_<port_name>` (spaces become `_`). Where it lives depends on your OS:

| OS | Port path |
|---|---|
| WSL / Linux | `/dev/<board_name>_<port_name>` |
| macOS | `~/dev/<board_name>_<port_name>` |

With the quick start config:

```bash
# WSL / Linux
ls /dev/VCU_*                       # /dev/VCU_Serial_Logging  /dev/VCU_SLCAN
tio /dev/VCU_Serial_Logging         # quit with Ctrl-T q

# macOS
ls ~/dev/VCU_*                      # ~/dev/VCU_Serial_Logging  ~/dev/VCU_SLCAN
tio ~/dev/VCU_Serial_Logging
```

On WSL / Linux, the first time, the dev shell asks for `sudo` to install the udev rule that creates these names.

🍎**macOS only🍏:** skip steps 2 and 3, and click "Allow" if it asks to let the accessory connect. The port names are set up when the dev shell loads. If you plug the board in after that, or move it to a different physical USB port on your computer, run `direnv reload`. The links stay in `~/dev` until you delete them, so they keep working across unplugs and reboots as long as you use the same USB port.

`tio` is a serial terminal that comes with the dev shell. When the board resets, `tio` searches for the port and reconnects once it's back. How long that takes depends on your OS:

| OS | Reconnect after reset |
|---|---|
| Native Linux / macOS | Instant (about a second) |
| WSL | About 5 seconds, since the board has to be passed back through from Windows |

No baud rate is needed over USB. Nothing prints until a terminal opens the port, since `LOG()` returns `-1` while nothing is connected.

Here's an example run of [`tests/Src/log_test.c`](../firmware/platform/tests/Src/log_test.c):

![terminal showing log_test output](../assets/picocom_log_test.png)

## Limits

- **Message size:** 511 bytes including the prefix. Longer messages are cut off. Override with `MAX_LOG_SIZE`.
- **Blocking:** `LOG()` waits if another task is logging to the same port or the host isn't reading fast enough. It gives up after about 100 ms for the port (`LOG_MTX_DELAY_TICKS`) and 250 ms for USB buffer space (`LOG_TX_TIMEOUT_TICKS`), then drops the whole message and returns `-1`. Nothing partial is ever sent.
- **Slow terminals cause drops.** Try to use serial applications that output directly to your terminal. PuTTY and other GUI clients read much more slowly than terminal-native clients like `tio`.
- **Tasks per port:** each task gets a log buffer from a pool of 5 per port (`NUM_LOG_BUFFERS`). Beyond 5 tasks, tasks share buffers and wait on each other.
- **Formatting** uses nanoprintf, which supports floats, field width and precision.
