#pragma once

#include "pinDefs.h"
#include "stm32xx_hal.h"
#include "RGB_LED.h"
#include "led.h"

#define CHARGER_EN_ACTIVE   GPIO_PIN_SET
#define CHARGER_EN_INACTIVE GPIO_PIN_RESET

#define CHG_PG_ASSERTED GPIO_PIN_SET
#define CHG_CC_ASSERTED GPIO_PIN_RESET

typedef enum {
    CHARGER_OK = 0,
    CHARGER_ERR_BAD_ARG,
    CHARGER_ERR_NOT_INIT,
    CHARGER_ERR_EN_STUCK,
    CHARGER_ERR_WTF
} charger_status_t;

typedef enum { CHARGER_OFF, CHARGER_ON } charger_command_t;
typedef enum {
    CHARGER_STATE_CC,
    CHARGER_STATE_CC_TO_CV,
    CHARGER_STATE_CV,
    CHARGER_STATE_DIHSABLED,
    CHARGER_STATE_NO_OUTPUT
} charger_state_t;

charger_status_t Charger_Init(void);
charger_status_t Charger_Write(charger_command_t newState);
charger_status_t Charger_readState(charger_state_t *state);