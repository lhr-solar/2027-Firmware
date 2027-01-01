#include "pinDefs.h"
#include "ChargerLEDs.h"
#include "RGB_LED.h"
#include "gpio_helpers.h"


static const gpio_pin_t leds[NUM_CHARGER_LEDS] = {
    [ELCON_LED_CHARGE] = {LED_CHARGE_PORT, LED_CHARGE_PIN},
    [ELCON_LED_FAULT] = {LED_FAULT_PORT, LED_FAULT_PIN},
    [ELCON_LED_HEART] = {LED_HEART_PORT, LED_HEART_PIN},
    [ELCON_LED_HV] = {LED_HV_PORT, LED_HV_PIN},
    [ELCON_LED_DEBUG] = {LED_DEBUG_PORT, LED_DEBUG_PIN},
    [ELCON_LED_BLUE] = {RGB_LED_DEFAULT_PORT, RGB_LED_DEFAULT_BLUE_PIN},
    [ELCON_LED_RED] = {RGB_LED_DEFAULT_PORT, RGB_LED_DEFAULT_RED_PIN},
    [ELCON_LED_GREEN] = {RGB_LED_DEFAULT_PORT, RGB_LED_DEFAULT_GREEN_PIN},
};

//clear led func
void ChargerLEDs_Clear(void) {
    for (int i = 0; i < NUM_CHARGER_LEDS; i++) {
        HAL_GPIO_WritePin(leds[i].port, leds[i].pin, GPIO_PIN_RESET);
    }
}

// Enable clocks, clear the LEDs, then configure the pins as outputs
elcon_led_status_t ChargerLEDs_Init(void) {
    // Verify that all GPIO ports are valid and enable their clocks
    for (int i = 0; i < NUM_CHARGER_LEDS; i++) {
        if (enable_gpio_clock(leds[i].port) != HAL_OK) {
            return ELCON_LED_ERROR;
        }
    }

    ChargerLEDs_Clear();

    GPIO_InitTypeDef cfg = {0};
    cfg.Mode = GPIO_MODE_OUTPUT_PP;
    cfg.Pull = GPIO_NOPULL;
    cfg.Speed = GPIO_SPEED_FREQ_LOW;

    for (int i = 0; i < NUM_CHARGER_LEDS; i++) {
        cfg.Pin = leds[i].pin;
        HAL_GPIO_Init(leds[i].port, &cfg);
    }

    return ELCON_LED_OK;
}

// Set the specified charger LED to on or off
elcon_led_status_t ChargerLEDs_Set(elcon_led_t led, bool on) {
    if (led >= NUM_CHARGER_LEDS) {
        return ELCON_LED_ERROR;
    }

    if (on) {
        HAL_GPIO_WritePin(leds[led].port, leds[led].pin, GPIO_PIN_SET);
    } else {
        HAL_GPIO_WritePin(leds[led].port, leds[led].pin, GPIO_PIN_RESET);
    }

    return ELCON_LED_OK;
}

// Toggle the specified charger LED
elcon_led_status_t ChargerLEDs_Toggle(elcon_led_t led) {
    if (led >= NUM_CHARGER_LEDS) {
        return ELCON_LED_ERROR;
    }
    HAL_GPIO_TogglePin(leds[led].port, leds[led].pin);
    return ELCON_LED_OK;
}