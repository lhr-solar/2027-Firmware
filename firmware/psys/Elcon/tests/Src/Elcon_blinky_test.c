#include "stm32xx_hal.h"
#include "ChargerLEDs.h"

int main(void) {
    HAL_Init();
    SystemClock_Config();

    if (ChargerLEDs_Init() != CLED_OK) {
        while (1) {
        }
    }

    while (1) {
        for (int i = 0; i < CLED_COUNT; i++) {
            ChargerLEDs_Clear();
            ChargerLEDs_Set((cled_t)i, true);
            HAL_Delay(125);
        }
    }
}