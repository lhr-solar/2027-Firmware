/* Refer to "firmeware/platform/README.md" for further usage instructions */
#pragma once

#define NANOPRINTF_USE_FIELD_WIDTH_FORMAT_SPECIFIERS 1
#define NANOPRINTF_USE_PRECISION_FORMAT_SPECIFIERS   1
#define NANOPRINTF_USE_LARGE_FORMAT_SPECIFIERS       1
#define NANOPRINTF_USE_SMALL_FORMAT_SPECIFIERS       1
#define NANOPRINTF_USE_FLOAT_FORMAT_SPECIFIERS       1
#define NANOPRINTF_USE_BINARY_FORMAT_SPECIFIERS      1
#define NANOPRINTF_USE_WRITEBACK_FORMAT_SPECIFIERS   0

#include <stdbool.h>
#include <stdint.h>
#include "UART.h"
#include "tusb_port.h"

// thank you ramesh
typedef enum { L_ERROR = 0, L_WARN, L_INFO, L_DEBUG, NUM_LOGGING_LEVELS } loggingLevel_t;

// mask bit for a level, OR together
#define LOG_BIT(l) (1u << (l))
// every level
#define LOG_ALL (LOG_BIT(NUM_LOGGING_LEVELS) - 1u)

int snprintf(char* buffer, size_t bufsz, char const* fmt, ...);

typedef struct {
    // mute [PREFIX] at the beginning of logged strings
    bool mute_prefix;
    // LOG_BIT(L_x) | ... -> only those levels print, others return -1. 0 -> all levels print.
    uint8_t levels;
    // USB poll task priority, must be above any task that calls LOG(). 0 -> USB_POLL_PRIO_DEFAULT.
    UBaseType_t usb_poll_prio;
    // USB product string and CDC port string (for udev rules ltr).
    const char* board_name;
    const char* port_names[NUM_CDC_INSTANCES];
} log_init_t;

/**
 * @brief Initializes logging over USB CDC. Also inits USB and starts the USB poll task.
 *
 * Call once from main after SystemClock_Config() and before vTaskStartScheduler().
 *
 * @param config    Optional settings, see log_init_t. NULL -> all levels print, prefix on,
 *                  default poll priority and USB names. NULL name fields keep their default,
 *                  names are truncated to 32 chars.
 *
 * @return true on success. false if already initialized or USB init failed.
 */
bool log_init(const log_init_t* config);

/**
 * @brief printf-style log to a USB CDC port, prefixed with "[LEVEL] " unless muted.
 *
 * Call from tasks only, not ISRs. Safe from multiple tasks, lines won't interleave.
 * Messages over MAX_LOG_SIZE - 1 bytes are cut off.
 *
 * May block for a few hundred ms if the host isn't reading fast enough. 
 *
 * @param port      CDC port, 0 to NUM_CDC_INSTANCES - 1.
 * @param level     One of loggingLevel_t, must be enabled in log_init_t.levels.
 * @param fmt       printf-style format string (nanoprintf).
 *
 * @return formatted length of ouput string on success. -1 if dropped.
 */
int LOG(uint8_t port, loggingLevel_t level, const char* fmt, ...);
