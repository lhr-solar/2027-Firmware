#include "charger.h"

int main() {
    HAL_Init();
    SystemClock_Config();
    LEDs_Init();
    Charger_Init();

    return 0;
}