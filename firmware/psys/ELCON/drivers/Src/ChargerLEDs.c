#include "pinDefs.h"
#include "ChargerLEDs.h"


static const gpio_pin_t leds[CLED_COUNT] = {
    [CLED_CHARGE] = {LED_CHARGE_PORT, LED_CHARGE_PIN},
    [CLED_FAULT] = {LED_FAULT_PORT, LED_FAULT_PIN},
    [CLED_HEART] = {LED_HEART_PORT, LED_HEART_PIN},
    [CLED_HV] = {LED_HV_PORT, LED_HV_PIN},
    [CLED_DEBUG] = {LED_DEBUG_PORT, LED_DEBUG_PIN},
    [CLED_BLUE] = {LED_BLUE_PORT, LED_BLUE_PIN},
    [CLED_RED] = {LED_RED_PORT, LED_RED_PIN},
    [CLED_GREEN] = {LED_GREEN_PORT, LED_GREEN_PIN},
};

static cled_status_t prvEnableGpioClock(GPIO_TypeDef* port) {
    if (port == GPIOA) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
    } else if (port == GPIOB) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
    } else if (port == GPIOC) {
        __HAL_RCC_GPIOC_CLK_ENABLE();
    } else {
        return CLED_ERROR;
    }
    return CLED_OK;
}

//clear led func
void ChargerLEDs_Clear(void) {
    for (int i = 0; i < CLED_COUNT; i++) {
        HAL_GPIO_WritePin(leds[i].port, leds[i].pin, GPIO_PIN_RESET);
    }
}

// Enable clocks, clear the LEDs, then configure the pins as outputs
cled_status_t ChargerLEDs_Init(void) {
    // Verify that all GPIO ports are valid and enable their clocks
    for (int i = 0; i < CLED_COUNT; i++) {
        if (prvEnableGpioClock(leds[i].port) != CLED_OK) {
            return CLED_ERROR;
        }
    }

    ChargerLEDs_Clear();

    GPIO_InitTypeDef cfg = {0};
    cfg.Mode = GPIO_MODE_OUTPUT_PP;
    cfg.Pull = GPIO_NOPULL;
    cfg.Speed = GPIO_SPEED_FREQ_LOW;

    for (int i = 0; i < CLED_COUNT; i++) {
        cfg.Pin = leds[i].pin;
        HAL_GPIO_Init(leds[i].port, &cfg);
    }

    return CLED_OK;
}

// Set the specified charger LED to on or off
cled_status_t ChargerLEDs_Set(cled_t led, bool on) {
    if (led >= CLED_COUNT) {
        return CLED_ERROR;
    }

    if (on) {
        HAL_GPIO_WritePin(leds[led].port, leds[led].pin, GPIO_PIN_SET);
    } else {
        HAL_GPIO_WritePin(leds[led].port, leds[led].pin, GPIO_PIN_RESET);
    }

    return CLED_OK;
}

// Toggle the specified charger LED
cled_status_t ChargerLEDs_Toggle(cled_t led) {
    if (led >= CLED_COUNT) {
        return CLED_ERROR;
    }
    HAL_GPIO_TogglePin(leds[led].port, leds[led].pin);
    return CLED_OK;
}