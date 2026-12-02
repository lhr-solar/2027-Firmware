#include "charger.h"

volatile charger_status_t charger_status = CHARGER_DIHSABLED;

// all place holders for now -- TODO: confirm with datasheet
#define LOOP_PERIOD_MS 500 
#define CHARGER_OFF_SETTLE_MS 500
#define CHARGER_TOGGLE_MS 500
#define CHARGER_ON_SETTLE_MS 500

int main() {
    HAL_Init();
    SystemClock_Config();
    LEDs_Init();
    Charger_Init();

    // initialized to OFF
    HAL_Delay(CHARGER_OFF_SETTLE_MS);

    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_ACTIVE) {
        Error_Handler();
    } 
    if (HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_PG_PIN) == CHG_PG_ASSERTED) {
        Error_Handler();
    } 
    if (HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == CHG_CC_ASSERTED) {
        Error_Handler();
    }

    // test turning ON
    Charger_Write(CHARGER_ON);
    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_INACTIVE) {
        Error_Handler();
    }

    // test turning OFF
    Charger_Write(CHARGER_OFF);
    
    HAL_Delay(CHARGER_OFF_SETTLE_MS);

    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_ACTIVE) {
        Error_Handler();
    } 
    if (HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_PG_PIN) == CHG_PG_ASSERTED) {
        Error_Handler();
    } 
    if (HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == CHG_CC_ASSERTED) {
        Error_Handler();
    }

    while (1) {
        Charger_Write(CHARGER_ON); // TODO: timed toggle

        charger_status = Charger_ReadStatus();

        statusLEDs_write(RED_LED, OFF);
        statusLEDs_write(BLUE_LED, OFF);
        statusLEDs_write(GREEN_LED, OFF);

        switch (charger_status) {
            case CHARGER_DIHSABLED: // no RGB
                break; 
            case CHARGER_NO_OUTPUT: // BLUE
                statusLEDs_write(BLUE_LED, ON);
                break;
            case CHARGER_CC: // RED
                statusLEDs_write(RED_LED, ON);
                break;
            case CHARGER_CC_TO_CV: // YELLOW
                statusLEDs_write(RED_LED, ON);
                statusLEDs_write(GREEN_LED, ON);
                break;
            case CHARGER_CV: // GREEN
                statusLEDs_write(GREEN_LED, ON);
                break;
        }
        statusLEDs_toggle(HEARTBEAT_LED);
        HAL_Delay(LOOP_PERIOD_MS);
    }
    return 0;
}