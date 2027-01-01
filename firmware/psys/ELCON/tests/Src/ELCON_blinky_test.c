#include "stm32xx_hal.h"
#include "ChargerLEDs.h"

#define LED_STEP_MS 125 // how long each LED stays lit during the chase, in milliseconds

int main(void) {

    if (HAL_Init() != HAL_OK) {
        Error_Handler();
    }

    SystemClock_Config();

    if (ChargerLEDs_Init() != ELCON_LED_OK) {
        Error_Handler();
    }

    while (true) {
        for (int i = 0; i < NUM_CHARGER_LEDS; i++) {
            ChargerLEDs_Clear();
            ChargerLEDs_Set((elcon_led_t)i, true);
            HAL_Delay(LED_STEP_MS);
        }
    }
}