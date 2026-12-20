#pragma once

#include "FreeRTOS.h"
#include "task.h"
#include "tusb.h"

// USB peripheral clock, NVIC and PCD init; call before tusb_init()
void MX_USB_PCD_Init(void);

// USB string descriptor overrides, call before tusb_init(). NULL keeps the default.
// Strings must stay valid forever (use literals), max 32 chars.
void usb_set_product_name(const char* name);
void usb_set_cdc_name(uint8_t port, const char* name);

// USB poll task priority when none is given; must be above any task that calls LOG()
#ifndef USB_POLL_PRIO_DEFAULT
    #define USB_POLL_PRIO_DEFAULT (tskIDLE_PRIORITY + 4)
#endif

// Creates the task that runs tud_task(). Call after tusb_init(), before the scheduler.
// log_init() already calls it. prio 0 -> USB_POLL_PRIO_DEFAULT. Later calls are ignored.
void usb_poll_task_create(UBaseType_t prio);
