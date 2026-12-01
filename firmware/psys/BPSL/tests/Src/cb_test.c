// Cell balancing test (make TEST=cb). Hardware: one BQ79616 EVM behind the BQ79600, cells 1-8 on a
// cell simulator / supply that can sink the balancing current.
//
// 1. Waits for a terminal on the USB serial port (LED blinks blue), so none of the run is missed.
// 2. Inits, wakes, auto-addresses and configures the chain, then stops any balancing and reads a
//    baseline of cell voltages.
// 3. Starts manual balancing on CB_TEST_CELL_MASK (cells 1, 3, 5, 7) of device 1 for 60 s.
// 4. Every CB_TEST_PERIOD_MS prints BAL_STAT, the time each balancing cell has left, the cell
//    voltages and their change from the baseline (LED blue, toggling). Balancing cells should read
//    lower and their neighbours higher while it runs.
// 5. Balances forever, for heat characterization: when the chip reports CB_DONE with every
//    selected cell done, it immediately starts the next CB_TEST_TIME_S cycle on the same cells.
//    Each cycle's prints show the cycle number and the total time since the first start.
//
// On any failure, or a cell below CB_TEST_CELL_FLOOR_MV, or balancing running more than
// CB_TEST_OVERRUN_S past its timer, it stops balancing, LED goes red, and it repeats the failure
// every CB_TEST_FAIL_REPEAT_MS without talking to the stack again, so the 2 s comm timeout shuts the
// BQ79616 down (which ends balancing even if the stop command failed).
//
// Probe: the CB pins of cells 1, 3, 5, 7 should show the balancing current; 2, 4, 6, 8 none.
// GDB: `p cb_test_fail_step`, `p cb_test_fail_status`, `p cb_test_bal_stat`, `p cb_test_elapsed_s`,
// `p cb_test_cycle`, `p cb_test_total_s`.
#include "stm32xx_hal.h"
#include "common.h"
#include "StatusLEDs.h"
#include "pinDefs.h"
#include "BQ79616.h"
#include "BQ79616_balance.h"
#include "printf.h"
#include "task.h"
#include "tusb_port.h"

// Task configuration, as bq_test.c
#define CB_TEST_TASK_STACK_SIZE (configMINIMAL_STACK_SIZE * 4) // printf needs the extra room
#define CB_TEST_TASK_PRIORITY   (tskIDLE_PRIORITY + 1)
#define USB_TASK_STACK_SIZE     (configMINIMAL_STACK_SIZE * 2)
#define USB_TASK_PRIORITY       (tskIDLE_PRIORITY + 2)

#define CB_TEST_NUM_DEVICES   1U      // BQ79616s behind the BQ79600 bridge
#define CB_TEST_DEV           1U      // the device that balances
#define CB_TEST_CELL_MASK     0x0055U // cells 1, 3, 5, 7: no two adjacent (NO_ADJ_CB)
#define CB_TEST_TIME          BQ_CB_TIME_60S
#define CB_TEST_TIME_S        60U  // CB_TEST_TIME in seconds
#define CB_TEST_STOP_ON_FAULT true // FLTSTOP_EN: any unmasked fault stops balancing

#define CB_TEST_PERIOD_MS       1000U // status/voltage print period
#define CB_TEST_OVERRUN_S       30U   // fail if CB_DONE hasn't come this long after the timer
#define CB_TEST_CELL_FLOOR_MV   2500U // fail if any cell reads below this while balancing
#define CB_TEST_FAIL_REPEAT_MS  5000U // how often a failure is printed again
#define CB_TEST_CONNECT_WAIT_MS 2000U // after the terminal connects, before starting

// bq_read_volt_temp() every period keeps the stack awake; it must outlast the period
#define CB_TEST_COMM_TIMEOUT BQ_COMM_TIMEOUT_2S
_Static_assert(CB_TEST_PERIOD_MS < 2000U,
               "CB_TEST_COMM_TIMEOUT would shut the stack down between reads");
_Static_assert((CB_TEST_CELL_MASK >> BQ_NUM_CELLS) == 0U,
               "CB_TEST_CELL_MASK has cells above BQ_NUM_CELLS");

/* One printed line. TinyUSB holds 64 bytes per port plus one packet in flight and drops what doesn't
 * fit, so each line is followed by a short wait for the USB task to send it. */
#define CB_TEST_LINE_LEN    96U
#define CB_TEST_LINE_GAP_MS 5U

static StaticTask_t xCbTestTaskBuffer;
static StackType_t xCbTestStack[CB_TEST_TASK_STACK_SIZE];
static StaticTask_t xUsbTaskBuffer;
static StackType_t xUsbStack[USB_TASK_STACK_SIZE];

// Where the failure happened, for GDB
typedef enum {
    CB_TEST_NONE = 0,
    CB_TEST_INIT,
    CB_TEST_WAKE,
    CB_TEST_AUTO_ADDRESS,
    CB_TEST_CONFIG,
    CB_TEST_STOP_BEFORE, // bq_cb_stop_all() before starting
    CB_TEST_BASELINE,    // reading the baseline voltages
    CB_TEST_START,       // bq_cb_start()
    CB_TEST_READ,        // reading voltages while balancing
    CB_TEST_STATUS,      // bq_cb_get_status() / bq_cb_get_remaining_s()
    CB_TEST_NOT_RUNNING, // CB_RUN cleared without CB_DONE, or ABORTFLT
    CB_TEST_CELL_FLOOR,  // a cell read below CB_TEST_CELL_FLOOR_MV
    CB_TEST_OVERRUN,     // no CB_DONE by CB_TEST_TIME_S + CB_TEST_OVERRUN_S
    CB_TEST_DONE_MASK,   // CB_DONE, but not every selected cell reports done
    CB_TEST_STOP_AFTER,  // bq_cb_stop_all() after CB_DONE
} cb_test_step_t;

volatile cb_test_step_t cb_test_fail_step = CB_TEST_NONE;
volatile bq_status_t cb_test_fail_status = BQ_OK;
volatile uint8_t cb_test_bal_stat = 0U;   // last BAL_STAT read
volatile uint32_t cb_test_elapsed_s = 0U; // seconds since this cycle's bq_cb_start()
volatile uint32_t cb_test_cycle = 0U;     // balancing cycles started, from 1
volatile uint32_t cb_test_total_s = 0U;   // seconds since the first cycle's bq_cb_start()

static void print_line(const char* line) {
    printf("%s\r\n", line);
    vTaskDelay(pdMS_TO_TICKS(CB_TEST_LINE_GAP_MS));
}

static void set_led(rgb_color_t color, bool on) {
    // can only fail if the color is out of range, which would be a bug
    if (StatusLEDs_SetHeartbeatColor(color) != LED_OK) {
        configASSERT(pdFALSE);
    }
    StatusLEDs_SetHeartbeat(on);
}

// Reads one set of cell voltages from CB_TEST_DEV
static bq_status_t read_cells(uint16_t cell_mv[BQ_NUM_CELLS]) {
    const bq_status_t status = bq_read_volt_temp();
    if (status != BQ_OK) {
        return status;
    }
    return bq_get_volts_mv(CB_TEST_DEV, cell_mv);
}

// "<label> v1 v2 ..." with each cell's mV, or its change from base when base isn't NULL
static void print_cells(const char* label, const uint16_t cell_mv[BQ_NUM_CELLS],
                        const uint16_t base_mv[BQ_NUM_CELLS]) {
    char line[CB_TEST_LINE_LEN];
    int len = snprintf(line, sizeof(line), "%s", label);

    for (uint8_t i = 0U; i < BQ_NUM_CELLS && len > 0 && (size_t)len < sizeof(line); i++) {
        if (base_mv == NULL) {
            len += snprintf(&line[len], sizeof(line) - (size_t)len, " %u", cell_mv[i]);
        } else {
            const int32_t delta = (int32_t)cell_mv[i] - (int32_t)base_mv[i];
            len += snprintf(&line[len], sizeof(line) - (size_t)len, " %+ld", (long)delta);
        }
    }
    print_line(line);
}

// True once a terminal has any of the USB serial ports open (printf only sends to those)
static bool terminal_connected(void) {
    for (uint8_t itf = 0U; itf < CFG_TUD_CDC; itf++) {
        if (tud_cdc_n_connected(itf)) {
            return true;
        }
    }
    return false;
}

static bool cell_selected(uint8_t cell) {
    return (CB_TEST_CELL_MASK & (1U << (cell - 1U))) != 0U;
}

// Fails the run: reports it, stops balancing, and records where and why for GDB
static void fail(cb_test_step_t step, const char* what, bq_status_t status) {
    char line[CB_TEST_LINE_LEN];

    set_led(RGB_RED, true);
    cb_test_fail_status = status;
    cb_test_fail_step = step;
    snprintf(line, sizeof(line), "FAIL: %s (%s)", what, bq_status_str(status));
    print_line(line);

    // best effort; if it fails, the comm timeout shuts the stack down once we stop talking
    const bq_status_t stop = bq_cb_stop_all();
    snprintf(line, sizeof(line), "bq_cb_stop_all after failure: %s", bq_status_str(stop));
    print_line(line);
}

// After a failed start or an abort: say which BAL_STAT bit and, for ABORTFLT, which fault
static void explain_bal_stat(void) {
    char line[CB_TEST_LINE_LEN];
    bq_cb_status_t cb;

    if (bq_cb_get_status(CB_TEST_DEV, &cb) != BQ_OK) {
        print_line("  (couldn't read BAL_STAT)");
        return;
    }
    cb_test_bal_stat = cb.bal_stat;
    snprintf(line, sizeof(line),
             "  BAL_STAT 0x%02X: invalid_conf %u aborted_fault %u run %u done %u", cb.bal_stat,
             cb.invalid_conf, cb.aborted_fault, cb.running, cb.done);
    print_line(line);

    if (cb.aborted_fault) {
        const bq_msg_frame_t msg = {
            .req = BQ_SINGLE_READ,
            .dev_addr = CB_TEST_DEV,
            .reg_addr = BQ_REG_FAULT_SUMMARY,
            .len = 1U,
        };
        static bq_response_frame_t frame[BQ_MAX_RESPONSE_FRAMES];
        if (bq_read(&msg, frame, BQ_MAX_RESPONSE_FRAMES) == BQ_OK) {
            snprintf(line, sizeof(line),
                     "  FAULT_SUMMARY 0x%02X (set CB_TEST_STOP_ON_FAULT false to ignore)",
                     frame[0].data[0]);
            print_line(line);
        }
    }
}

// "t= 12s BAL_STAT 0x08 left s: c1 50 c3 50 ..." for the selected cells
static bq_status_t print_status(const bq_cb_status_t* cb, uint32_t elapsed_s) {
    char line[CB_TEST_LINE_LEN];
    int len = snprintf(line, sizeof(line),
                       "t=%3lus BAL_STAT 0x%02X%s%s done 0x%02X left s:", (unsigned long)elapsed_s,
                       cb->bal_stat, cb->paused ? " PAUSED" : "", cb->ot_paused ? "(die hot)" : "",
                       cb->done_mask);

    for (uint8_t cell = 1U; cell <= BQ_NUM_CELLS && len > 0 && (size_t)len < sizeof(line); cell++) {
        if (!cell_selected(cell)) {
            continue;
        }
        uint32_t left_s = 0U;
        const bq_status_t status = bq_cb_get_remaining_s(CB_TEST_DEV, cell, &left_s);
        if (status != BQ_OK) {
            return status;
        }
        if (left_s == BQ_CB_REMAINING_NONE) {
            len += snprintf(&line[len], sizeof(line) - (size_t)len, " c%u --", cell);
        } else {
            len += snprintf(&line[len], sizeof(line) - (size_t)len, " c%u %lu", cell,
                            (unsigned long)left_s);
        }
    }
    print_line(line);
    return BQ_OK;
}

// Brings the chain up, then balances in back-to-back cycles forever. Returns only on a failure,
// after fail() has reported it and stopped balancing.
static void run_test(void) {
    uint16_t base_mv[BQ_NUM_CELLS];
    uint16_t cell_mv[BQ_NUM_CELLS];
    bq_cb_status_t cb;
    char line[CB_TEST_LINE_LEN];
    bq_status_t status;

    status = bq_wake();
    if (status != BQ_OK) {
        fail(CB_TEST_WAKE, "bq_wake", status);
        return;
    }
    status = bq_auto_address();
    if (status != BQ_OK) {
        fail(CB_TEST_AUTO_ADDRESS, "bq_auto_address", status);
        return;
    }
    status = bq_config(CB_TEST_COMM_TIMEOUT);
    if (status != BQ_OK) {
        fail(CB_TEST_CONFIG, "bq_config", status);
        return;
    }
    print_line("wake, auto-address, config OK");

    // a WAKE already cleared balancing; this checks the stop path before relying on it
    status = bq_cb_stop_all();
    if (status != BQ_OK) {
        fail(CB_TEST_STOP_BEFORE, "bq_cb_stop_all before start", status);
        return;
    }

    status = read_cells(base_mv);
    if (status != BQ_OK) {
        fail(CB_TEST_BASELINE, "baseline read", status);
        return;
    }
    print_cells("baseline mV:", base_mv, NULL);

    bool first = true;
    TickType_t first_start = 0U;

    // one balancing cycle per pass, forever; every exit is a failure
    while (true) {
        cb_test_cycle++;
        snprintf(line, sizeof(line),
                 "cycle %lu: starting CB: dev %u, mask 0x%04X, %u s, stop on fault %u",
                 (unsigned long)cb_test_cycle, CB_TEST_DEV, CB_TEST_CELL_MASK, CB_TEST_TIME_S,
                 CB_TEST_STOP_ON_FAULT);
        print_line(line);

        status = bq_cb_start(CB_TEST_DEV, CB_TEST_CELL_MASK, CB_TEST_TIME, CB_TEST_STOP_ON_FAULT);
        if (status != BQ_OK) {
            if (status == BQ_ERR_VERIFY) {
                explain_bal_stat(); // before fail(): its BAL_GO resets INVALID_CBCONF
            }
            fail(CB_TEST_START, "bq_cb_start", status);
            return;
        }
        const TickType_t start = xTaskGetTickCount();
        if (cb_test_cycle == 1U) {
            first_start = start;
        }
        print_line("CB running");

        while (true) {
            set_led(RGB_BLUE, true);
            cb_test_elapsed_s = (uint32_t)((xTaskGetTickCount() - start) / configTICK_RATE_HZ);
            cb_test_total_s = (uint32_t)((xTaskGetTickCount() - first_start) / configTICK_RATE_HZ);

            status = read_cells(cell_mv);
            if (status != BQ_OK) {
                fail(CB_TEST_READ, "cell read while balancing", status);
                return;
            }

            status = bq_cb_get_status(CB_TEST_DEV, &cb);
            if (status != BQ_OK) {
                fail(CB_TEST_STATUS, "bq_cb_get_status", status);
                return;
            }
            cb_test_bal_stat = cb.bal_stat;

            status = print_status(&cb, cb_test_elapsed_s);
            if (status != BQ_OK) {
                fail(CB_TEST_STATUS, "bq_cb_get_remaining_s", status);
                return;
            }
            print_cells("cells mV:", cell_mv, NULL);
            print_cells("vs base: ", cell_mv, base_mv);

            if (first) {
                print_line(
                    "  (left s should start near 60; ~12 means BAL_TIME is in raw steps, see "
                    "BQ79616_balance.c)");
                first = false;
            }

            for (uint8_t i = 0U; i < BQ_NUM_CELLS; i++) {
                if (cell_mv[i] < CB_TEST_CELL_FLOOR_MV) {
                    snprintf(line, sizeof(line), "cell %u at %u mV, below the %u mV floor", i + 1U,
                             cell_mv[i], CB_TEST_CELL_FLOOR_MV);
                    print_line(line);
                    fail(CB_TEST_CELL_FLOOR, "cell below floor", BQ_OK);
                    return;
                }
            }

            if (cb.done) {
                break;
            }
            if (cb.aborted_fault || cb.invalid_conf || !cb.running) {
                explain_bal_stat();
                fail(CB_TEST_NOT_RUNNING, "balancing stopped without CB_DONE", BQ_OK);
                return;
            }
            if (cb_test_elapsed_s > CB_TEST_TIME_S + CB_TEST_OVERRUN_S) {
                fail(CB_TEST_OVERRUN, "no CB_DONE long after the timer should have run out", BQ_OK);
                return;
            }

            StatusLEDs_ToggleHeartbeat();
            vTaskDelay(pdMS_TO_TICKS(CB_TEST_PERIOD_MS / 2U));
            StatusLEDs_ToggleHeartbeat();
            vTaskDelay(pdMS_TO_TICKS(CB_TEST_PERIOD_MS / 2U));
        }

        snprintf(line, sizeof(line),
                 "cycle %lu: CB_DONE after %lu s (timer %u s), done mask 0x%04X, "
                 "total %lu s",
                 (unsigned long)cb_test_cycle, (unsigned long)cb_test_elapsed_s, CB_TEST_TIME_S,
                 cb.done_mask, (unsigned long)cb_test_total_s);
        print_line(line);
        if ((cb.done_mask & CB_TEST_CELL_MASK) != CB_TEST_CELL_MASK) {
            fail(CB_TEST_DONE_MASK, "CB_DONE but not every selected cell is done", BQ_OK);
            return;
        }
        // straight into the next cycle: bq_cb_start() rewrites the timers and sends BAL_GO again
    }
}

static void vCbTestTask(void* pvParameters) {
    (void)pvParameters;
    const bq_init_struct_t bq_cfg = {
        .tx_pin = BQ79600_UART_TX_PIN,
        .rx_pin = BQ79600_UART_RX_PIN,
        .tx_rx_port = BQ79600_UART_PORT,
        .fault_pin = BQ79600_NFAULT_PIN,
        .fault_port = BQ79600_NFAULT_PORT,
        .huart = husart3,
        .uart_af = BQ79600_UART_AF,
        .wake_tim = BQ79600_WAKE_TIM,
        .wake_tim_channel = BQ79600_WAKE_TIM_CHANNEL,
        .wake_tim_af = BQ79600_WAKE_TIM_AF,
        .wake_tim_complementary = BQ79600_WAKE_TIM_COMPLEMENTARY,
        .num_devices = CB_TEST_NUM_DEVICES,
    };
    char line[CB_TEST_LINE_LEN];

    // nothing touches the stack until someone is watching, so the whole run is on screen
    set_led(RGB_BLUE, false);
    while (!terminal_connected()) {
        StatusLEDs_ToggleHeartbeat();
        vTaskDelay(pdMS_TO_TICKS(250U));
    }
    vTaskDelay(pdMS_TO_TICKS(CB_TEST_CONNECT_WAIT_MS));
    print_line("\r\nCB test start");

    const bq_status_t init = bq_init(bq_cfg);
    if (init != BQ_OK) {
        fail(CB_TEST_INIT, "bq_init", init);
    } else {
        run_test(); // balances forever; returns only on a failure
    }

    // failed: keep saying so, and leave the stack alone so its comm timeout shuts it down
    while (true) {
        snprintf(line, sizeof(line), "FAILED at step %u (%s). Reset to run again.",
                 (unsigned)cb_test_fail_step, bq_status_str(cb_test_fail_status));
        print_line(line);
        vTaskDelay(pdMS_TO_TICKS(CB_TEST_FAIL_REPEAT_MS));
    }
}

// Runs TinyUSB's device stack: enumeration, and sending what printf queues
static void vUsbTask(void* pvParameters) {
    (void)pvParameters;

    while (true) {
        tud_task(); // blocks until the USB interrupt queues an event
    }
}

int main(void) {
    if (HAL_Init() != HAL_OK) {
        Error_Handler();
    }

    SystemClock_Config();

    if (StatusLEDs_Init() != LED_OK) {
        Error_Handler();
    }

    // USB peripheral first (48 MHz clock, interrupts), then printf_init() starts TinyUSB on it
    MX_USB_PCD_Init();
    if (!printf_init()) {
        Error_Handler();
    }

    TaskHandle_t handle = xTaskCreateStatic(vUsbTask, "USB", USB_TASK_STACK_SIZE, NULL,
                                            USB_TASK_PRIORITY, xUsbStack, &xUsbTaskBuffer);
    configASSERT(handle != NULL);

    handle = xTaskCreateStatic(vCbTestTask, "CB Test", CB_TEST_TASK_STACK_SIZE, NULL,
                               CB_TEST_TASK_PRIORITY, xCbTestStack, &xCbTestTaskBuffer);
    configASSERT(handle != NULL);
    (void)handle;

    vTaskStartScheduler();

    // only reached if the scheduler failed to start
    Error_Handler();
}
