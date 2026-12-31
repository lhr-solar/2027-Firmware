#include "charger.h"
#include "log.h"


charger_state_t charger_state = CHARGER_STATE_DIHSABLED;

static TIM_HandleTypeDef htim_rgb;
static rgb_led_handle_t rgb_led;

// all place holders for now -- TODO: confirm with datasheet i will do after testing hardware
#define CHARGER_OFF_SETTLE_MS 500
#define CHARGER_TOGGLE_MS     500
#define CHARGER_ON_SETTLE_MS  500
#define LOOP_PERIOD_MS        500

static StaticTask_t charger_task_buffer;
static StackType_t charger_task_stack[512];

static void Charger_Task(void* pvParameters) {
    // initialized to OFF
    vTaskDelay(pdMS_TO_TICKS(CHARGER_OFF_SETTLE_MS));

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

    vTaskDelay(pdMS_TO_TICKS(CHARGER_OFF_SETTLE_MS));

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
        if (Charger_Write(CHARGER_ON) != CHARGER_OK) { // TODO: timed toggle
            Error_Handler();
        }

        if (Charger_readState(&charger_state) != CHARGER_OK) {
            Error_Handler();
        }

        rgb_led_color_t rgb_led_color = RGB_LED_OFF;

        switch (charger_state) {
            case CHARGER_STATE_NO_OUTPUT: // BLUE
                rgb_led_color = RGB_LED_BLUE;
                break;
            case CHARGER_STATE_CC: // RED
                rgb_led_color = RGB_LED_RED;
                break;
            case CHARGER_STATE_CC_TO_CV: // YELLOW
                rgb_led_color = RGB_LED_YELLOW;
                break;
            case CHARGER_STATE_CV: // GREEN
                rgb_led_color = RGB_LED_GREEN;
                break;
            default:
                rgb_led_color = RGB_LED_WHITE;
                break;
        }

        rgb_led_set(&rgb_led, rgb_led_color, portMAX_DELAY);

        statusLEDs_toggle(HEARTBEAT_LED);
        vTaskDelay(pdMS_TO_TICKS(LOOP_PERIOD_MS));
    }
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    LEDs_Init();

    if (Charger_Init() != CHARGER_OK) {
        Error_Handler();
    }
    if (rgb_led_init(&rgb_led, &htim_rgb, &RGB_LED_DEFAULT_CONFIG) != RGB_LED_OK) {
        Error_Handler();
    }

    xTaskCreateStatic(Charger_Task, "Charger_Task", sizeof(charger_task_stack) / sizeof(StackType_t), NULL,
                      tskIDLE_PRIORITY + 2, charger_task_stack, &charger_task_buffer);

    vTaskStartScheduler();
    while (1) {
    }

    Error_Handler();
    return 0;
}