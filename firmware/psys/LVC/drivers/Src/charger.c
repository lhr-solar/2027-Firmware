#include "charger.h"

// TPS552872RYQR EN pin is active high
// PG open drain active high
// CC open drain active low

#define CHARGER_EN_ACTIVE GPIO_PIN_SET 
#define CHARGER_EN_INACTIVE GPIO_PIN_RESET

static charger_command_t lastCommand = CHARGER_OFF; 

void Charger_Init(void) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOE_CLK_ENABLE();

    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Pin = CHARGE_EN_PIN;

    HAL_GPIO_WritePin(CHARGE_EN_PORT, CHARGE_EN_PIN, CHARGER_EN_INACTIVE);
    lastCommand = CHARGER_OFF;

    HAL_GPIO_Init(CHARGE_EN_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pin = CHG_CC_PIN;
    HAL_GPIO_Init(CHG_CC_PORT, &GPIO_InitStruct);
    GPIO_InitStruct.Pin = CHG_PG_PIN;
    HAL_GPIO_Init(CHG_PG_PORT, &GPIO_InitStruct);
}

void Charger_Write(charger_command_t newState) {
    if (newState > CHARGER_ON) return;
    HAL_GPIO_WritePin(CHARGE_EN_PORT, CHARGE_EN_PIN, newState == CHARGER_ON ? CHARGER_EN_ACTIVE : CHARGER_EN_INACTIVE);
    lastCommand = newState;
}

charger_status_t Charger_ReadStatus(void) {
    bool pg_good = HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_PG_PIN) == GPIO_PIN_SET;
    bool cc_active = HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == GPIO_PIN_RESET;
    if(lastCommand == CHARGER_ON) {
        if(!pg_good && cc_active) {
            return CHARGER_CC;
        } else if(pg_good && cc_active) {
            return CHARGER_CC_TO_CV;
        } else if(pg_good && !cc_active) {
            return CHARGER_CV;
        } 
        return CHARGER_NO_OUTPUT;
    }
    return CHARGER_DIHSABLED;
}