#include "BQ79616_balance.h"
#include <stddef.h>        // NULL
#include "FreeRTOS.h"
#include "task.h"          // vTaskDelay

/* The CB timers sit top cell first: CB_CELL<BQ_NUM_CELLS>_CTRL at the lowest address up to
 * CB_CELL1_CTRL at 0x0327, so the block for cells 1..BQ_NUM_CELLS starts here and timers[i] in it
 * is cell BQ_NUM_CELLS - i. */
#define CB_TIMER_BASE       BQ_REG_CB_CELL_CTRL(BQ_NUM_CELLS)
#define CB_CELL_TO_IDX(c)   (BQ_NUM_CELLS - (c))

#define CB_ALL_CELLS_MASK   ((uint16_t)((1UL << BQ_NUM_CELLS) - 1U))

/* BAL_TIME[6:0] counts 5 s steps, or 5 min steps when TIME_UNIT is set (BQ79616 6.5.4.7.11 p153).
 * The datasheet's wording ("in sec with 5sec step") could also mean TIME is already in seconds;
 * 5 s steps is the reading under which 7 bits cover the 600 min maximum. Check it on hardware:
 * right after a 60 s start this should report about 60 s, not 12. */
#define CB_TIME_STEP_S      5U
#define CB_TIME_STEP_MIN_S  300U

// Replies for this file's reads, static like BQ79616.c's: one bq_response_frame_t is ~130 bytes
static bq_response_frame_t s_frames[BQ_MAX_RESPONSE_FRAMES];

// A BQ79616 a single read/write can reach. Excludes the bridge (0). Always false before bq_init().
static bool cb_dev_valid(uint8_t dev_addr)
{
    return dev_addr >= 1U && dev_addr <= bq_get_num_devices();
}

static uint8_t count_bits(uint16_t mask)
{
    uint8_t n = 0U;

    while (mask != 0U) {
        mask &= (uint16_t)(mask - 1U);
        n++;
    }
    return n;
}

static bq_status_t read_byte(uint8_t dev_addr, uint16_t reg_addr, uint8_t *value)
{
    const bq_msg_frame_t msg = {
        .req      = BQ_SINGLE_READ,
        .dev_addr = dev_addr,
        .reg_addr = reg_addr,
        .len      = 1U,
    };
    const bq_status_t status = bq_read(&msg, s_frames, BQ_MAX_RESPONSE_FRAMES);

    if (status == BQ_OK) {
        *value = s_frames[0].data[0];
    }
    return status;
}

static bq_status_t write_byte(bq_req_t req, uint8_t dev_addr, uint16_t reg_addr, uint8_t value)
{
    const bq_msg_frame_t msg = {
        .req      = req,
        .dev_addr = dev_addr,
        .reg_addr = reg_addr,
        .data     = &value,
        .len      = 1U,
    };
    return bq_write(&msg);
}

/* Writes the whole CB timer block for cells 1..BQ_NUM_CELLS (timers[] in register order, see
 * CB_TIMER_BASE), in frames of at most BQ_MAX_WRITE_LEN bytes */
static bq_status_t write_timers(bq_req_t req, uint8_t dev_addr, const uint8_t timers[BQ_NUM_CELLS])
{
    for (uint8_t off = 0U; off < BQ_NUM_CELLS; off += BQ_MAX_WRITE_LEN) {
        const uint8_t left = (uint8_t)(BQ_NUM_CELLS - off);
        const bq_msg_frame_t msg = {
            .req      = req,
            .dev_addr = dev_addr,
            .reg_addr = (uint16_t)(CB_TIMER_BASE + off),
            .data     = &timers[off],
            .len      = (left > BQ_MAX_WRITE_LEN) ? BQ_MAX_WRITE_LEN : left,
        };
        const bq_status_t status = bq_write(&msg);
        if (status != BQ_OK) {
            return status;
        }
    }
    return BQ_OK;
}

// True if a read-back timer block matches what was written. Only TIME[4:0] is compared.
static bool timers_match(const uint8_t read[BQ_NUM_CELLS], const uint8_t expected[BQ_NUM_CELLS])
{
    for (uint8_t i = 0U; i < BQ_NUM_CELLS; i++) {
        if ((read[i] & BQ_REG_CB_CELL_CTRL_TIME_MASK) != expected[i]) {
            return false;
        }
    }
    return true;
}

bq_status_t bq_cb_start(uint8_t dev_addr, uint16_t cell_mask, bq_cb_time_t time, bool stop_on_fault)
{
    uint8_t timers[BQ_NUM_CELLS];
    uint8_t stat = 0U;
    const uint32_t code = (uint32_t)time;
    bq_status_t status;

    // all checked before anything is sent; the chip would refuse the last three with INVALID_CBCONF
    if (!cb_dev_valid(dev_addr)) {
        return BQ_ERR_PARAM;
    }
    if (code == 0U || code > BQ_REG_CB_CELL_CTRL_TIME_MASK) {
        return BQ_ERR_PARAM;
    }
    if (cell_mask == 0U || (cell_mask & (uint16_t)~CB_ALL_CELLS_MASK) != 0U) {
        return BQ_ERR_PARAM;
    }
    if ((cell_mask & (uint16_t)(cell_mask >> 1)) != 0U) {          // adjacent cells, NO_ADJ_CB = 1
        return BQ_ERR_PARAM;
    }
    if (count_bits(cell_mask) > BQ_CB_MAX_CHANNELS) {
        return BQ_ERR_PARAM;
    }

    // every cell gets a timer, so cells left out of cell_mask are switched off by this start
    for (uint8_t cell = 1U; cell <= BQ_NUM_CELLS; cell++) {
        const bool on = (cell_mask & (1U << (cell - 1U))) != 0U;
        timers[CB_CELL_TO_IDX(cell)] = on ? (uint8_t)code : 0U;
    }

    status = write_timers(BQ_SINGLE_WRITE, dev_addr, timers);
    if (status != BQ_OK) {
        return status;
    }

    // check before BAL_GO, which samples whatever the timers hold
    const bq_msg_frame_t read = {
        .req      = BQ_SINGLE_READ,
        .dev_addr = dev_addr,
        .reg_addr = CB_TIMER_BASE,
        .len      = BQ_NUM_CELLS,
    };
    status = bq_read(&read, s_frames, BQ_MAX_RESPONSE_FRAMES);
    if (status != BQ_OK) {
        return status;
    }
    if (!timers_match(s_frames[0].data, timers)) {
        return BQ_ERR_VERIFY;
    }

    /* Manual control (AUTO_BAL = 0), no OTCB, no action when done (BAL_ACT = 00), not paused */
    const uint8_t ctrl2 = (uint8_t)(BQ_REG_BAL_CTRL2_BAL_GO | (stop_on_fault ? BQ_REG_BAL_CTRL2_FLTSTOP_EN : 0U));
    status = write_byte(BQ_SINGLE_WRITE, dev_addr, BQ_REG_BAL_CTRL2, ctrl2);
    if (status != BQ_OK) {
        return status;
    }

    // INVALID_CBCONF is updated on every BAL_GO, so a set bit here is about this start
    for (uint32_t ms = 0U; ; ms++) {
        status = read_byte(dev_addr, BQ_REG_BAL_STAT, &stat);
        if (status != BQ_OK) {
            return status;
        }
        if ((stat & (BQ_REG_BAL_STAT_INVALID_CBCONF | BQ_REG_BAL_STAT_ABORTFLT)) != 0U) {
            return BQ_ERR_VERIFY;
        }
        if ((stat & BQ_REG_BAL_STAT_CB_RUN) != 0U) {
            return BQ_OK;
        }
        if (ms >= BQ_CB_STAT_TIMEOUT_MS) {
            return BQ_ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(1U));
    }
}

bq_status_t bq_cb_stop_all(void)
{
    static const uint8_t zeros[BQ_NUM_CELLS] = {0};
    const uint8_t num_devices = bq_get_num_devices();
    bq_status_t status;

    if (num_devices == 0U) {
        return BQ_ERR_PARAM;
    }

    status = write_timers(BQ_STACK_WRITE, 0U, zeros);
    if (status != BQ_OK) {
        return status;
    }

    /* Every timer has to read 0 before BAL_GO: a device that missed the write would reload its old
     * timers on BAL_GO and start balancing again from the top */
    const bq_msg_frame_t read_timers = {
        .req      = BQ_STACK_READ,
        .reg_addr = CB_TIMER_BASE,
        .len      = BQ_NUM_CELLS,
    };
    status = bq_read(&read_timers, s_frames, BQ_MAX_RESPONSE_FRAMES);
    if (status != BQ_OK) {
        return status;
    }
    for (uint8_t i = 0U; i < num_devices; i++) {
        if (s_frames[i].dev_addr == 0U || s_frames[i].dev_addr > num_devices) {
            return BQ_ERR_FRAME;
        }
        if (!timers_match(s_frames[i].data, zeros)) {
            return BQ_ERR_VERIFY;
        }
    }

    // BAL_GO with every timer at 0 stops balancing; CB_PAUSE and FLTSTOP_EN go back to 0 with it
    status = write_byte(BQ_STACK_WRITE, 0U, BQ_REG_BAL_CTRL2, BQ_REG_BAL_CTRL2_BAL_GO);
    if (status != BQ_OK) {
        return status;
    }

    const bq_msg_frame_t read_stat = {
        .req      = BQ_STACK_READ,
        .reg_addr = BQ_REG_BAL_STAT,
        .len      = 1U,
    };
    for (uint32_t ms = 0U; ; ms++) {
        bool any_running = false;

        status = bq_read(&read_stat, s_frames, BQ_MAX_RESPONSE_FRAMES);
        if (status != BQ_OK) {
            return status;
        }
        for (uint8_t i = 0U; i < num_devices; i++) {
            if ((s_frames[i].data[0] & BQ_REG_BAL_STAT_CB_RUN) != 0U) {
                any_running = true;
            }
        }
        if (!any_running) {
            return BQ_OK;
        }
        if (ms >= BQ_CB_STAT_TIMEOUT_MS) {
            return BQ_ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(1U));
    }
}

bq_status_t bq_cb_get_status(uint8_t dev_addr, bq_cb_status_t *status)
{
    uint8_t stat = 0U;

    if (status == NULL || !cb_dev_valid(dev_addr)) {
        return BQ_ERR_PARAM;
    }

    bq_status_t result = read_byte(dev_addr, BQ_REG_BAL_STAT, &stat);
    if (result != BQ_OK) {
        return result;
    }

    // CB_COMPLETE1 (cells 16..9) then CB_COMPLETE2 (cells 8..1)
    const bq_msg_frame_t read = {
        .req      = BQ_SINGLE_READ,
        .dev_addr = dev_addr,
        .reg_addr = BQ_REG_CB_COMPLETE1,
        .len      = 2U,
    };
    result = bq_read(&read, s_frames, BQ_MAX_RESPONSE_FRAMES);
    if (result != BQ_OK) {
        return result;
    }

    const uint16_t done = (uint16_t)(((uint16_t)s_frames[0].data[0] << 8) | s_frames[0].data[1]);
    status->done_mask     = done & CB_ALL_CELLS_MASK;
    status->bal_stat      = stat;
    status->running       = (stat & BQ_REG_BAL_STAT_CB_RUN) != 0U;
    status->paused        = (stat & BQ_REG_BAL_STAT_CB_INPAUSE) != 0U;
    status->ot_paused     = (stat & BQ_REG_BAL_STAT_OT_PAUSE_DET) != 0U;
    status->done          = (stat & BQ_REG_BAL_STAT_CB_DONE) != 0U;
    status->aborted_fault = (stat & BQ_REG_BAL_STAT_ABORTFLT) != 0U;
    status->invalid_conf  = (stat & BQ_REG_BAL_STAT_INVALID_CBCONF) != 0U;

    return BQ_OK;
}

bq_status_t bq_cb_get_remaining_s(uint8_t dev_addr, uint8_t cell, uint32_t *seconds)
{
    uint8_t raw = 0U;

    if (seconds == NULL || !cb_dev_valid(dev_addr) || cell == 0U || cell > BQ_NUM_CELLS) {
        return BQ_ERR_PARAM;
    }

    // latch this cell's remaining time into BAL_TIME
    bq_status_t status = write_byte(BQ_SINGLE_WRITE, dev_addr, BQ_REG_BAL_CTRL3,
                                    (uint8_t)(BQ_REG_BAL_CTRL3_SEL(cell) | BQ_REG_BAL_CTRL3_BAL_TIME_GO));
    if (status != BQ_OK) {
        return status;
    }
    // the datasheet gives no latch time; a tick is plenty next to the 5 s resolution
    vTaskDelay(pdMS_TO_TICKS(1U));

    status = read_byte(dev_addr, BQ_REG_BAL_TIME, &raw);
    if (status != BQ_OK) {
        return status;
    }

    const uint32_t steps = raw & BQ_REG_BAL_TIME_TIME_MASK;
    if (steps == BQ_REG_BAL_TIME_INVALID) {
        *seconds = BQ_CB_REMAINING_NONE;
    } else {
        *seconds = steps * (((raw & BQ_REG_BAL_TIME_UNIT_MIN) != 0U) ? CB_TIME_STEP_MIN_S : CB_TIME_STEP_S);
    }
    return BQ_OK;
}
