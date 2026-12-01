/**
 * @file BQ79616_balance.h
 * @brief Passive cell balancing on the BQ79616s, through the BQ79616 driver (BQ79616.h).
 *
 * @details
 * Each BQ79616 has an internal balancing FET (CBFET) per cell and a countdown timer per cell
 * (CB_CELLn_CTRL). Writing BAL_CTRL2[BAL_GO] = 1 samples every balancing setting and turns on the
 * CBFETs whose timer isn't 0; each channel stops by itself when its timer runs out. BQ79616
 * §6.3.3 p33-38 (SLUSF21A).
 *
 * This driver only uses manual control (BAL_CTRL2[AUTO_BAL] = 0): exactly the cells asked for are
 * on, with no odd/even duty cycling. The chip then accepts at most 8 cells at once and, with
 * DEV_CONF[NO_ADJ_CB] at its reset value of 1 (this driver never changes it), no two adjacent
 * cells. bq_cb_start() rejects anything else before sending it.
 *
 * How to Use This Driver:
 *
 *  1. Bring the chain up as usual: bq_init(), bq_wake(), bq_auto_address(), bq_config().
 *
 *  2. bq_cb_start() sets the timers on one BQ79616 and starts balancing.
 *
 *  3. Poll bq_cb_get_status() / bq_cb_get_remaining_s(). Keep talking to the stack more often than
 *     the comm timeout given to bq_config(), or the BQ79616s shut down (which also ends balancing).
 *
 *  4. bq_cb_stop_all() ends balancing on every BQ79616. Call it on every exit path.
 *
 * Usage Notes:
 *
 *  - Same rules as BQ79616.h: one task only, and every call blocks with vTaskDelay().
 *
 *  - A WAKE resets the balancing registers, so balancing ends after bq_wake() and has to be started
 *    again after bq_auto_address() and bq_config().
 *
 *  - While a cell is balancing, its VCELL reading is pulled down (and its neighbours' pushed up) by
 *    the balancing current through the CB resistors. Readings taken during balancing are not true
 *    open-circuit cell voltages; pause or stop balancing first if they need to be.
 *
 *  - The chip pauses balancing by itself if its die near the CBFETs passes TCB_WARN (105 C typ,
 *    BQ79616 §6.3.3.1.3 p36); BAL_STAT[OT_PAUSE_DET] shows it.
 *
 * Not implemented yet (TODO):
 *
 *  - auto (odd/even duty-cycled) balancing, and balancing two adjacent cells
 *  - stop-by-voltage (VCB_DONE_THRESH, needs the UV protector running) and thermistor pause (OTCB,
 *    needs the GPIOs in ADC + OTUT mode instead of bq_config()'s ADC-only)
 *  - CB_PAUSE, e.g. to take true cell readings mid-balance
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "BQ79616.h"

/* CB_CELLn_CTRL[TIME] codes, BQ79616 6.5.4.7.1 p151. Every code 0x01-0x1F is valid: 0x05-0x10 are
 * 10-120 min in 10 min steps, 0x11-0x1F are 150-540 min in 30 min steps and then 600 min. */
typedef enum {
    BQ_CB_TIME_10S    = 0x01,
    BQ_CB_TIME_30S    = 0x02,
    BQ_CB_TIME_60S    = 0x03,
    BQ_CB_TIME_300S   = 0x04,
    BQ_CB_TIME_10MIN  = 0x05,
    BQ_CB_TIME_120MIN = 0x10,
    BQ_CB_TIME_600MIN = 0x1F,
} bq_cb_time_t;

// bq_cb_get_remaining_s() result when the chip has no valid time: balancing stopped or never started
#define BQ_CB_REMAINING_NONE    UINT32_MAX

// One BQ79616's balancing state, from bq_cb_get_status()
typedef struct bq_cb_status_t {
    uint16_t done_mask;     // bit (n - 1) set: cell n's balancing has finished (CB_COMPLETE1/2)
    uint8_t bal_stat;       // raw BAL_STAT, BQ_REG_BAL_STAT_* bits
    bool running;           // CB_RUN: at least one cell is balancing (stays set while paused)
    bool paused;            // CB_INPAUSE: paused by the die-temperature warning, OTCB or CB_PAUSE
    bool ot_paused;         // OT_PAUSE_DET: the pause is from the die-temperature warning (or OTCB)
    bool done;              // CB_DONE: every selected cell has finished
    bool aborted_fault;     // ABORTFLT: stopped by an unmasked fault (stop_on_fault was set)
    bool invalid_conf;      // INVALID_CBCONF: the last BAL_GO was refused (too many or adjacent cells)
} bq_cb_status_t;

/**
 * @brief Starts manual cell balancing on one BQ79616: the cells in cell_mask balance for time, and
 *        every other cell on that device is turned off.
 * @param dev_addr      Device address, 1..num_devices (1 is the bottom of the stack).
 * @param cell_mask     Bit (n - 1) selects cell n, for cells 1..BQ_NUM_CELLS. At least one and at
 *                      most BQ_CB_MAX_CHANNELS cells, and no two adjacent (e.g. 0x55 = 1, 3, 5, 7).
 * @param time          Timer for every selected cell, a bq_cb_time_t (or any code 0x01-0x1F).
 * @param stop_on_fault Sets BAL_CTRL2[FLTSTOP_EN]: any unmasked fault on this device stops all of
 *                      its balancing (BAL_STAT[ABORTFLT]).
 * @details Writes every CB_CELLn_CTRL for cells 1..BQ_NUM_CELLS, reads them back, sends BAL_GO,
 *          then waits up to BQ_CB_STAT_TIMEOUT_MS for BAL_STAT[CB_RUN]. A new start replaces
 *          whatever this device was balancing, and restarts every timer.
 * @return BQ_OK once CB_RUN is set; BQ_ERR_PARAM if an argument is invalid, or before bq_init()
 *         (checked before anything is sent); BQ_ERR_VERIFY if a timer reads back wrong or the chip refused or
 *         aborted the start (BAL_STAT[INVALID_CBCONF] or [ABORTFLT]: bq_cb_get_status() says
 *         which); BQ_ERR_TIMEOUT if CB_RUN never sets; or the failing read/write's error.
 *         A failure after BAL_GO can leave this device balancing: call bq_cb_stop_all().
 */
bq_status_t bq_cb_start(uint8_t dev_addr, uint16_t cell_mask, bq_cb_time_t time, bool stop_on_fault);

/**
 * @brief Stops balancing on every BQ79616: zeroes every CB_CELLn_CTRL and sends BAL_GO, the
 *        datasheet's forced stop (BQ79616 §6.3.3.3.2 p38). Also clears CB_PAUSE and FLTSTOP_EN.
 * @details Reads the timers back and waits up to BQ_CB_STAT_TIMEOUT_MS for CB_RUN to clear on
 *          every device. Safe to call when nothing is balancing.
 * @return BQ_OK; BQ_ERR_PARAM if num_devices is 0 or before bq_init(); BQ_ERR_VERIFY if a timer
 *         didn't clear (BAL_GO is then not sent, so nothing restarts); BQ_ERR_FRAME if a reply names a device outside the chain; BQ_ERR_TIMEOUT if a
 *         device still shows CB_RUN; or the failing read/write's error.
 */
bq_status_t bq_cb_stop_all(void);

/**
 * @brief Reads one BQ79616's BAL_STAT and CB_COMPLETE1/2.
 * @param dev_addr Device address, 1..num_devices.
 * @param status   Filled in on BQ_OK.
 * @return BQ_OK; BQ_ERR_PARAM if status is NULL or dev_addr isn't in the chain (always, before
 *         bq_init()); or the failing read's error.
 */
bq_status_t bq_cb_get_status(uint8_t dev_addr, bq_cb_status_t *status);

/**
 * @brief Reads the balancing time one cell has left (BAL_CTRL3[BAL_TIME_GO], then BAL_TIME).
 * @param dev_addr Device address, 1..num_devices.
 * @param cell     Cell 1..BQ_NUM_CELLS.
 * @param seconds  Filled with the time left in s, in 5 s steps (5 min steps above 635 s), or
 *                 BQ_CB_REMAINING_NONE if that device isn't balancing.
 * @return BQ_OK; BQ_ERR_PARAM if an argument is invalid or before bq_init(); or the failing
 *         read/write's error.
 */
bq_status_t bq_cb_get_remaining_s(uint8_t dev_addr, uint8_t cell, uint32_t *seconds);
