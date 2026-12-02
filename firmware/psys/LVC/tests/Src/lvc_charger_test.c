#include "charger.h"

volatile charger_status_t charger_status = CHARGER_DIHSABLED;

#define CHG_PG_ASSERTED GPIO_PIN_SET
#define CHG_CC_ASSERTED GPIO_PIN_RESET

#define LOOP_PERIOD_MS 500

int main() {
    HAL_Init();
    SystemClock_Config();
    LEDs_Init();
    Charger_Init();

    // initialized to OFF
    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_ACTIVE || HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_CC_PORT) == pg_good || HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == cc_active) {
        Error_Handler();
    }

    HAL_Delay(500);

    // test turning ON
    Charger_Write(CHARGER_ON);
    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_INACTIVE) {
        Error_Handler();
    }

    HAL_Delay(500);

    // test turning OFF
    Charger_Write(CHARGER_OFF);
    if (HAL_GPIO_ReadPin(CHARGE_EN_PORT, CHARGE_EN_PIN) == CHARGER_EN_ACTIVE || HAL_GPIO_ReadPin(CHG_PG_PORT, CHG_CC_PORT) == pg_good || HAL_GPIO_ReadPin(CHG_CC_PORT, CHG_CC_PIN) == cc_active) {
        Error_Handler();
    }

    while (1) {
        Charger_Write(CHARGER_ON);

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
        HAL_Delay(500);
    }
    return 0;
}