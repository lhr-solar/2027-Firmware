// Cell balancing test (make TEST=cb). Hardware: one BQ79616 EVM behind the BQ79600, cells 1-8 on a
// cell simulator / supply that can sink the balancing current.
//
// 1. Waits for a terminal on the USB serial port (LED blinks blue), so none of the run is missed.
// 2. Inits, wakes, auto-addresses and configures the chain, then stops any balancing and reads a
//    baseline of cell voltages.
// 3. Starts manual balancing on CB_TEST_CELL_MASK of device 1 for 60 s: the even cells 2, 4, 6, 8
//    by default, or the odd cells 1, 3, 5, 7 with CB_TEST_EVEN 0.
// 4. Every CB_TEST_PERIOD_MS prints a block: a header (cycle, time, RUNNING/PAUSED/DONE, BAL_STAT)
//    and one row per cell. Balancing rows are marked ">>" with state BALANCING and their time left;
//    every row shows mV now, baseline and change (LED blue, toggling). Under the table: the
//    BQ79616 die temperature (now, start, max; the chip pauses balancing above 105 C) and the
//    GPIO1-8 thermistors with their change since the baseline. Balancing is passive: each
//    selected cell bleeds into its own CB resistor, nothing goes to another cell. Balancing cells
//    read lower and their neighbours higher while it runs, from CB current in the sense path.
// 5. Balances forever, for heat characterization: when the chip reports CB_DONE with every
//    selected cell done, it immediately starts the next CB_TEST_TIME_S cycle on the same cells.
//    Each cycle's prints show the cycle number and the total time since the first start.
//
// On any failure, or a cell below CB_TEST_CELL_FLOOR_MV, or balancing running more than
// CB_TEST_OVERRUN_S past its timer, it stops balancing, LED goes red, and it repeats the failure
// every CB_TEST_FAIL_REPEAT_MS without talking to the stack again, so the 2 s comm timeout shuts the
// BQ79616 down (which ends balancing even if the stop command failed).
//
// Probe: the CB pins of the balancing cells (2, 4, 6, 8 by default) should show the balancing
// current; the others none.
// GDB: `p cb_test_fail_step`, `p cb_test_fail_status`, `p cb_test_bal_stat`, `p cb_test_elapsed_s`,
// `p cb_test_cycle`, `p cb_test_total_s`, `p cb_test_die_mc`, `p cb_test_die_max_mc`.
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

#define CB_TEST_NUM_DEVICES 1U // BQ79616s behind the BQ79600 bridge
#define CB_TEST_DEV         1U // the device that balances

/* Which cells balance for the whole run: 1 = even cells 2, 4, 6, 8; 0 = odd cells 1, 3, 5, 7.
 * Manual balancing can't run two adjacent cells at once (NO_ADJ_CB), so the other set stays idle.
 * Override with -DCB_TEST_EVEN=0. */
#ifndef CB_TEST_EVEN
    #define CB_TEST_EVEN 1
#endif
#if CB_TEST_EVEN
    #define CB_TEST_CELL_MASK 0x00AAU // cells 2, 4, 6, 8
#else
    #define CB_TEST_CELL_MASK 0x0055U // cells 1, 3, 5, 7
#endif

#define CB_TEST_TIME          BQ_CB_TIME_60S
#define CB_TEST_TIME_S        60U  // CB_TEST_TIME in seconds
#define CB_TEST_STOP_ON_FAULT true // FLTSTOP_EN: any unmasked fault stops balancing

#define CB_TEST_PERIOD_MS       1000U // status/voltage print period
#define CB_TEST_OVERRUN_S       30U   // fail if CB_DONE hasn't come this long after the timer
#define CB_TEST_CELL_FLOOR_MV   2500U // fail if any cell reads below this while balancing
#define CB_TEST_FAIL_REPEAT_MS  5000U // how often a failure is printed again
#define CB_TEST_CONNECT_WAIT_MS 2000U // after the terminal connects, before starting
// Only printed, for reading the die temperature: TCB_WARN, the die temperature above which the chip
// pauses balancing by itself (105 C typ, BQ79616 5.5 p10 and 6.3.3.1.3 p36)
#define CB_TEST_TCB_WARN_C 105U

// bq_read_volt_temp() every period keeps the stack awake; it must outlast the period
#define CB_TEST_COMM_TIMEOUT BQ_COMM_TIMEOUT_2S
_Static_assert(CB_TEST_PERIOD_MS < 2000U,
               "CB_TEST_COMM_TIMEOUT would shut the stack down between reads");
_Static_assert((CB_TEST_CELL_MASK & (CB_TEST_CELL_MASK << 1)) == 0U,
               "CB_TEST_CELL_MASK has adjacent cells, which NO_ADJ_CB refuses");
_Static_assert((CB_TEST_CELL_MASK >> BQ_NUM_CELLS) == 0U,
               "CB_TEST_CELL_MASK has cells above BQ_NUM_CELLS");

/* One printed line. TinyUSB holds 64 bytes per port plus one packet in flight and drops what doesn't
 * fit, so each line is followed by a short wait for the USB task to send it. */
#define CB_TEST_LINE_LEN    96U
#define CB_TEST_LINE_GAP_MS 5U

// Status table columns: marker, cell, state, time left, mV now, baseline mV, change
#define CB_TEST_HDR_FMT "%-2s %4s  %-10s %6s  %7s  %7s  %7s"
#define CB_TEST_ROW_FMT "%-2s %4u  %-10s %6s  %7u  %7u  %+7ld"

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
    CB_TEST_READ,        // reading voltages or temperatures while balancing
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
volatile int32_t cb_test_die_mc = BQ_TEMP_INVALID_MC;     // last die temperature, milli-degC
volatile int32_t cb_test_die_max_mc = BQ_TEMP_INVALID_MC; // hottest die temperature this run

// One set of readings from CB_TEST_DEV
typedef struct {
    uint16_t cell_mv[BQ_NUM_CELLS];
    int32_t therm_mc[BQ_NUM_GPIO]; // GPIO1..8, BQ_TEMP_INVALID_MC where there's no thermistor
    int32_t die_mc;                // DIETEMP1, BQ_TEMP_INVALID_MC if never converted
} cb_test_meas_t;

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

// DIETEMP1 from the last main ADC run, the die temperature near the balancing FETs' sensors
static bq_status_t read_die_mc(int32_t* die_mc) {
    const bq_msg_frame_t msg = {
        .req = BQ_SINGLE_READ,
        .dev_addr = CB_TEST_DEV,
        .reg_addr = BQ_REG_DIETEMP1_HI,
        .len = 2U, // HI then LO in one read, as the chip locks LO between them
    };
    static bq_response_frame_t frame[BQ_MAX_RESPONSE_FRAMES];

    const bq_status_t status = bq_read(&msg, frame, BQ_MAX_RESPONSE_FRAMES);
    if (status != BQ_OK) {
        return status;
    }
    const int16_t raw = (int16_t)(((uint16_t)frame[0].data[0] << 8) | frame[0].data[1]);
    *die_mc =
        (raw == BQ_ADC_RESULT_INVALID) ? BQ_TEMP_INVALID_MC : (int32_t)raw * BQ_DIETEMP_MC_PER_LSB;
    return BQ_OK;
}

// Runs the ADC once and reads CB_TEST_DEV's cell voltages, thermistors and die temperature
static bq_status_t read_meas(cb_test_meas_t* m) {
    bq_status_t status = bq_read_volt_temp();
    if (status == BQ_OK) {
        status = bq_get_volts_mv(CB_TEST_DEV, m->cell_mv);
    }
    if (status == BQ_OK) {
        status = bq_get_temps_mc(CB_TEST_DEV, m->therm_mc);
    }
    if (status == BQ_OK) {
        status = read_die_mc(&m->die_mc);
    }
    if (status == BQ_OK && m->die_mc != BQ_TEMP_INVALID_MC) {
        cb_test_die_mc = m->die_mc;
        if (cb_test_die_max_mc == BQ_TEMP_INVALID_MC || m->die_mc > cb_test_die_max_mc) {
            cb_test_die_max_mc = m->die_mc;
        }
    }
    return status;
}

// milli-degC as "41.2" ("+41.2" with sign_always), or "--" for BQ_TEMP_INVALID_MC
static void fmt_mc(char* buf, size_t size, int32_t mc, bool sign_always) {
    if (mc == BQ_TEMP_INVALID_MC) {
        snprintf(buf, size, "--");
        return;
    }
    const int32_t tenths = (mc >= 0) ? (mc + 50) / 100 : (mc - 50) / 100;
    const uint32_t mag = (uint32_t)((tenths < 0) ? -tenths : tenths);
    const char* sign = (tenths < 0) ? "-" : (sign_always ? "+" : "");
    snprintf(buf, size, "%s%lu.%lu", sign, (unsigned long)(mag / 10U), (unsigned long)(mag % 10U));
}

/* Temperatures under each table (and at the baseline):
 *   die    41.2 C   start 25.1   max 43.0   (pauses above 105 C)
 *   therm C   G1 25.3  G2 --  ...           GPIO1..8 now
 *   vs base   G1 +0.2  G2 --  ...           change since the baseline (only when base isn't NULL)
 */
static void print_temps(const cb_test_meas_t* now, const cb_test_meas_t* base) {
    char line[CB_TEST_LINE_LEN];
    char t[3][12];

    fmt_mc(t[0], sizeof(t[0]), now->die_mc, false);
    if (base == NULL) {
        snprintf(line, sizeof(line), "   die %6s C   (balancing pauses above %u C)", t[0],
                 CB_TEST_TCB_WARN_C);
    } else {
        fmt_mc(t[1], sizeof(t[1]), base->die_mc, false);
        fmt_mc(t[2], sizeof(t[2]), cb_test_die_max_mc, false);
        snprintf(line, sizeof(line), "   die %6s C   start %s   max %s   (pauses above %u C)", t[0],
                 t[1], t[2], CB_TEST_TCB_WARN_C);
    }
    print_line(line);

    int len = snprintf(line, sizeof(line), "   therm C ");
    for (uint8_t i = 0U; i < BQ_NUM_GPIO && len > 0 && (size_t)len < sizeof(line); i++) {
        fmt_mc(t[0], sizeof(t[0]), now->therm_mc[i], false);
        len += snprintf(&line[len], sizeof(line) - (size_t)len, " G%u %5s", i + 1U, t[0]);
    }
    print_line(line);

    if (base == NULL) {
        return;
    }
    len = snprintf(line, sizeof(line), "   vs base ");
    for (uint8_t i = 0U; i < BQ_NUM_GPIO && len > 0 && (size_t)len < sizeof(line); i++) {
        int32_t delta = BQ_TEMP_INVALID_MC;
        if (now->therm_mc[i] != BQ_TEMP_INVALID_MC && base->therm_mc[i] != BQ_TEMP_INVALID_MC) {
            delta = now->therm_mc[i] - base->therm_mc[i];
        }
        fmt_mc(t[0], sizeof(t[0]), delta, true);
        len += snprintf(&line[len], sizeof(line) - (size_t)len, " G%u %5s", i + 1U, t[0]);
    }
    print_line(line);
}

static bool cell_selected(uint8_t cell) {
    return (CB_TEST_CELL_MASK & (1U << (cell - 1U))) != 0U;
}

// "1, 3, 5, 7" for the cells set in mask, or "none"
static void cells_str(char* buf, size_t size, uint16_t mask) {
    int len = 0;

    buf[0] = '\0';
    for (uint8_t cell = 1U; cell <= BQ_NUM_CELLS && len >= 0 && (size_t)len < size; cell++) {
        if ((mask & (1U << (cell - 1U))) != 0U) {
            len += snprintf(&buf[len], size - (size_t)len, "%s%u", (len == 0) ? "" : ", ", cell);
        }
    }
    if (len == 0) {
        snprintf(buf, size, "none");
    }
}

// "baseline (nothing balancing), mV: c1 3750 c2 3751 ...", then its temperatures
static void print_baseline(const cb_test_meas_t* base) {
    char line[CB_TEST_LINE_LEN];
    int len = snprintf(line, sizeof(line), "baseline (nothing balancing), mV:");

    for (uint8_t i = 0U; i < BQ_NUM_CELLS && len > 0 && (size_t)len < sizeof(line); i++) {
        len +=
            snprintf(&line[len], sizeof(line) - (size_t)len, " c%u %u", i + 1U, base->cell_mv[i]);
    }
    print_line(line);
    print_temps(base, NULL);
}

// Once at start: what this run balances, and how to read the tables that follow
static void print_plan(void) {
    char line[CB_TEST_LINE_LEN];
    char cells[32];

    print_line("============================== CB test plan ==============================");
    snprintf(line, sizeof(line),
             "BQ79616 dev %u, passive balancing. Each BALANCING cell bleeds its", CB_TEST_DEV);
    print_line(line);
    print_line("own charge into its CB resistor as heat; nothing goes into another cell.");
    cells_str(cells, sizeof(cells), CB_TEST_CELL_MASK);
    snprintf(line, sizeof(line), "  BALANCING: cells %s (mask 0x%04X)", cells, CB_TEST_CELL_MASK);
    print_line(line);
    cells_str(cells, sizeof(cells), (uint16_t)(~CB_TEST_CELL_MASK & ((1U << BQ_NUM_CELLS) - 1U)));
    snprintf(line, sizeof(line), "  idle:      cells %s", cells);
    print_line(line);
    snprintf(line, sizeof(line), "  %u s per cycle, cycles back to back forever, stop on fault: %s",
             CB_TEST_TIME_S, CB_TEST_STOP_ON_FAULT ? "yes" : "no");
    print_line(line);
    print_line("Rows marked >> are balancing. While they are, they read LOW and the idle");
    print_line("cells next to them read HIGH: CB current in the sense path, not charge moving.");
    print_line("==========================================================================");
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

static const char* step_str(cb_test_step_t step) {
    switch (step) {
        case CB_TEST_NONE:
            return "none";
        case CB_TEST_INIT:
            return "bq_init";
        case CB_TEST_WAKE:
            return "bq_wake";
        case CB_TEST_AUTO_ADDRESS:
            return "bq_auto_address";
        case CB_TEST_CONFIG:
            return "bq_config";
        case CB_TEST_STOP_BEFORE:
            return "stop before start";
        case CB_TEST_BASELINE:
            return "baseline read";
        case CB_TEST_START:
            return "bq_cb_start";
        case CB_TEST_READ:
            return "cell read while balancing";
        case CB_TEST_STATUS:
            return "balancing status read";
        case CB_TEST_NOT_RUNNING:
            return "balancing stopped early";
        case CB_TEST_CELL_FLOOR:
            return "cell below floor";
        case CB_TEST_OVERRUN:
            return "no CB_DONE (overrun)";
        case CB_TEST_DONE_MASK:
            return "CB_DONE with cells not done";
        case CB_TEST_STOP_AFTER:
            return "stop after CB_DONE";
    }
    return "?";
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

/* One status block per period: a header with the cycle, time and overall state, then a row per
 * cell saying whether it is balancing, its time left, and its voltage against the baseline:
 *
 *   -- cycle 2 | t= 12/60 s | total 73 s | RUNNING | BAL_STAT 0x08
 *      cell  state        left   now mV  base mV   change
 *   >>    1  BALANCING    50 s     3712     3750      -38
 *         2  idle            -     3765     3750      +15
 *      ...
 *      die   41.2 C   start 25.1   max 43.0   (pauses above 105 C)
 *      therm C  G1  25.3 G2    -- ...
 *      vs base  G1  +0.2 G2    -- ...
 */
static bq_status_t print_status(const bq_cb_status_t* cb, const cb_test_meas_t* now,
                                const cb_test_meas_t* base) {
    char line[CB_TEST_LINE_LEN];
    uint32_t left_s[BQ_NUM_CELLS];

    // every read first, so a failure doesn't leave half a table on screen
    for (uint8_t cell = 1U; cell <= BQ_NUM_CELLS; cell++) {
        left_s[cell - 1U] = BQ_CB_REMAINING_NONE;
        if (cell_selected(cell)) {
            const bq_status_t status = bq_cb_get_remaining_s(CB_TEST_DEV, cell, &left_s[cell - 1U]);
            if (status != BQ_OK) {
                return status;
            }
        }
    }

    const char* overall = "NOT RUNNING";
    if (cb->done) {
        overall = "DONE";
    } else if (cb->paused) {
        overall = cb->ot_paused ? "PAUSED (die hot)" : "PAUSED";
    } else if (cb->running) {
        overall = "RUNNING";
    }

    print_line("");
    snprintf(line, sizeof(line), "-- cycle %lu | t=%3lu/%u s | total %lu s | %s | BAL_STAT 0x%02X",
             (unsigned long)cb_test_cycle, (unsigned long)cb_test_elapsed_s, CB_TEST_TIME_S,
             (unsigned long)cb_test_total_s, overall, cb->bal_stat);
    print_line(line);
    // header and rows share CB_TEST_ROW_FMT's column widths, so the columns line up
    snprintf(line, sizeof(line), CB_TEST_HDR_FMT, "", "cell", "state", "left", "now mV", "base mV",
             "change");
    print_line(line);

    for (uint8_t cell = 1U; cell <= BQ_NUM_CELLS; cell++) {
        const uint8_t i = cell - 1U;
        const bool selected = cell_selected(cell);
        const char* state = "idle";
        char left[12] = "-";

        if (selected) {
            if ((cb->done_mask & (1U << i)) != 0U) {
                state = "done";
            } else if (cb->paused) {
                state = "PAUSED";
            } else if (cb->running) {
                state = "BALANCING";
            } else {
                state = "stopped";
            }
            if (left_s[i] != BQ_CB_REMAINING_NONE) {
                snprintf(left, sizeof(left), "%lu s", (unsigned long)left_s[i]);
            }
        }

        const int32_t delta = (int32_t)now->cell_mv[i] - (int32_t)base->cell_mv[i];
        snprintf(line, sizeof(line), CB_TEST_ROW_FMT, selected ? ">>" : "  ", cell, state, left,
                 now->cell_mv[i], base->cell_mv[i], (long)delta);
        print_line(line);
    }
    print_temps(now, base);
    return BQ_OK;
}

// Brings the chain up, then balances in back-to-back cycles forever. Returns only on a failure,
// after fail() has reported it and stopped balancing.
static void run_test(void) {
    static cb_test_meas_t base; // static: two sets of readings are a lot for this task's stack
    static cb_test_meas_t now;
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
    print_plan();

    // a WAKE already cleared balancing; this checks the stop path before relying on it
    status = bq_cb_stop_all();
    if (status != BQ_OK) {
        fail(CB_TEST_STOP_BEFORE, "bq_cb_stop_all before start", status);
        return;
    }

    status = read_meas(&base);
    if (status != BQ_OK) {
        fail(CB_TEST_BASELINE, "baseline read", status);
        return;
    }
    print_baseline(&base);

    bool first = true;
    TickType_t first_start = 0U;
    char cells[32];

    // one balancing cycle per pass, forever; every exit is a failure
    while (true) {
        cb_test_cycle++;
        cells_str(cells, sizeof(cells), CB_TEST_CELL_MASK);
        print_line("");
        snprintf(line, sizeof(line),
                 "==== cycle %lu START: balancing cells %s on dev %u for %u s ====",
                 (unsigned long)cb_test_cycle, cells, CB_TEST_DEV, CB_TEST_TIME_S);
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

        while (true) {
            set_led(RGB_BLUE, true);
            cb_test_elapsed_s = (uint32_t)((xTaskGetTickCount() - start) / configTICK_RATE_HZ);
            cb_test_total_s = (uint32_t)((xTaskGetTickCount() - first_start) / configTICK_RATE_HZ);

            status = read_meas(&now);
            if (status != BQ_OK) {
                fail(CB_TEST_READ, "cell/temperature read while balancing", status);
                return;
            }

            status = bq_cb_get_status(CB_TEST_DEV, &cb);
            if (status != BQ_OK) {
                fail(CB_TEST_STATUS, "bq_cb_get_status", status);
                return;
            }
            cb_test_bal_stat = cb.bal_stat;

            status = print_status(&cb, &now, &base);
            if (status != BQ_OK) {
                fail(CB_TEST_STATUS, "bq_cb_get_remaining_s", status);
                return;
            }

            if (first) {
                snprintf(line, sizeof(line),
                         "  (left should start near %u s; ~%u means BAL_TIME is in raw 5 s steps)",
                         CB_TEST_TIME_S, CB_TEST_TIME_S / 5U);
                print_line(line);
                first = false;
            }

            for (uint8_t i = 0U; i < BQ_NUM_CELLS; i++) {
                if (now.cell_mv[i] < CB_TEST_CELL_FLOOR_MV) {
                    snprintf(line, sizeof(line), "cell %u (%s) at %u mV, below the %u mV floor",
                             i + 1U, cell_selected(i + 1U) ? "balancing" : "idle", now.cell_mv[i],
                             CB_TEST_CELL_FLOOR_MV);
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

        cells_str(cells, sizeof(cells), cb.done_mask);
        print_line("");
        snprintf(line, sizeof(line),
                 "==== cycle %lu END: CB_DONE at t=%lu s (timer %u s), total %lu s ====",
                 (unsigned long)cb_test_cycle, (unsigned long)cb_test_elapsed_s, CB_TEST_TIME_S,
                 (unsigned long)cb_test_total_s);
        print_line(line);
        snprintf(line, sizeof(line), "     finished balancing: cells %s (mask 0x%04X)", cells,
                 cb.done_mask);
        print_line(line);
        if ((cb.done_mask & CB_TEST_CELL_MASK) != CB_TEST_CELL_MASK) {
            cells_str(cells, sizeof(cells), (uint16_t)(CB_TEST_CELL_MASK & ~cb.done_mask));
            snprintf(line, sizeof(line), "     NOT finished: cells %s", cells);
            print_line(line);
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
        snprintf(line, sizeof(line), "FAILED at step %u, %s (%s), cycle %lu. Reset to run again.",
                 (unsigned)cb_test_fail_step, step_str(cb_test_fail_step),
                 bq_status_str(cb_test_fail_status), (unsigned long)cb_test_cycle);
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
