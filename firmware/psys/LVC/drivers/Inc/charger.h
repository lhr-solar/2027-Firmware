#pragma once

#include "pinDefs.h"
#include "stm32xx_hal.h"

#define CHARGER_EN_ACTIVE GPIO_PIN_SET 
#define CHARGER_EN_INACTIVE GPIO_PIN_RESET

#define CHG_PG_ASSERTED GPIO_PIN_SET
#define CHG_CC_ASSERTED GPIO_PIN_RESET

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