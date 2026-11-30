#pragma once

#include "pinDefs.h"
#include "stm32xx_hal.h"

typedef enum {
    CHARGER_OFF,
    CHARGER_ON
} charger_command_t;
typedef enum {
    CHARGER_CC,
    CHARGER_CC_TO_CV,
    CHARGER_CV,
    CHARGER_DIHSABLED,
    CHARGER_NO_OUTPUT
} charger_status_t;

void Charger_Init(void);
void Charger_Write(charger_command_t newState);
charger_status_t Charger_ReadStatus(void);