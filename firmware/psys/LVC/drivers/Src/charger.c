#include "charger.h"
#include <stdbool.h>

// TPS552872RYQR EN pin is active high
// PG open drain active high
// CC open drain active low

static charger_command_t lastCommand = CHARGER_OFF;
static bool charger_initialized = false;

charger_status_t Charger_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOE_CLK_ENABLE();

    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Pin = CHARGE_EN_PIN;

    HAL_GPIO_WritePin(CHARGE_EN_PORT, CHARGE_EN_PIN, CHARGER_EN_INACTIVE);

    lastCommand = CHARGER_OFF;

    HAL_GPIO_Init(CHARGE_EN_PORT, &GPIO_InitStruct);

    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) != CHARGER_EN_INACTIVE) {
        return CHARGER_ERR_EN_STUCK;
    }

    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pin = CHG_CC_PIN;
    HAL_GPIO_Init(CHG_CC_PORT, &GPIO_InitStruct);
    GPIO_InitStruct.Pin = CHG_PG_PIN;
    HAL_GPIO_Init(CHG_PG_PORT, &GPIO_InitStruct);

    if (HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_PG_PIN) == CHG_PG_ASSERTED) {
        return CHARGER_ERR_WTF;
    }

    charger_initialized = true;
    return CHARGER_OK;
}

charger_status_t Charger_Write(charger_command_t newState) {
    if (newState > CHARGER_ON)
        return CHARGER_ERR_BAD_ARG;

    if (!charger_initialized)
        return CHARGER_ERR_NOT_INIT;

    HAL_GPIO_WritePin(CHARGE_EN_PORT, CHARGE_EN_PIN,
                      newState == CHARGER_ON ? CHARGER_EN_ACTIVE : CHARGER_EN_INACTIVE);
    lastCommand = newState;
    return CHARGER_OK;
}

charger_status_t Charger_readState(charger_state_t* state) {
    if (state == NULL)
        return CHARGER_ERR_BAD_ARG;

    if (!charger_initialized)
        return CHARGER_ERR_NOT_INIT;

    bool pg_good = HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_PG_PIN) == CHG_PG_ASSERTED;
    bool cc_active = HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == CHG_CC_ASSERTED;
    if (lastCommand == CHARGER_ON) {
        if (!pg_good && cc_active) {
            *state = CHARGER_STATE_CC;
        } else if (pg_good && cc_active) {
            *state = CHARGER_STATE_CC_TO_CV;
        } else if (pg_good && !cc_active) {
            *state = CHARGER_STATE_CV;
        } else {
            *state = CHARGER_STATE_NO_OUTPUT;
        }
    } else {
        *state = CHARGER_STATE_DIHSABLED;
    }
    return CHARGER_OK;
}