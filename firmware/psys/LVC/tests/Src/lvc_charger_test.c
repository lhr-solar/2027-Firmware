#include "charger.h"
#include "RGB_LED.h"

volatile charger_state_t charger_state = CHARGER_DIHSABLED;

// all place holders for now -- TODO: confirm with datasheet
#define LOOP_PERIOD_MS        500
#define CHARGER_OFF_SETTLE_MS 500
#define CHARGER_TOGGLE_MS     500
#define CHARGER_ON_SETTLE_MS  500

static StaticTask_t can_task_buffer;
static StackType_t can_task_stack[512];

static void can_task(void* pvParameters) {

    
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    LEDs_Init();
    Charger_Init();

    xTaskCreateStatic(Charger_Task, "Charger_Task", sizeof(charger_task_stack), NULL, tskIDLE_PRIORITY + 2, charger_task_stack, &charger_task_buffer);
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
        if (Charger_Write(CHARGER_ON) != CHARGER_OK); {// TODO: timed toggle
            Error_Handler();
        }

        if (Charger_readState(&charger_state) != CHARGER_OK); {
            Error_Handler();
        }

        statusLEDs_write(RED_LED, OFF);
        statusLEDs_write(BLUE_LED, OFF);
        statusLEDs_write(GREEN_LED, OFF);

        switch (charger_state) {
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