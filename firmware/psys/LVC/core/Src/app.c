#include "stm32xx_hal.h"
#include "pinDefs.h"
#include "variant.h"
#include "fake.h"

int main() {
    HAL_Init();
    SystemClock_Config();

    Heartbeat_Clock_Init();               // enable clock for LED_PORT

    while (1) {
    }

    return 0;
}
