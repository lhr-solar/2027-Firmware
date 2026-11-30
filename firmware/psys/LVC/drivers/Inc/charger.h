#pragma once

#include "pinDefs.h"
#include "stm32xx_hal.h"

typedef enum {
    CHARGER_OFF,
    CHARGER_ON
} charger_command_t;

typedef enum {
    NO_INPUT,
    CHARGING,
    DONE
} charger_status_t;

void Charger_Init(void);
void charger_write(charger_command_t newState);
charger_status_t charger_readStatus(void);