#pragma once
/**
 * @file ChargerLEDs.h
 * @brief Driver for the Elcon charger board's LEDs
 *
 * Call order: ChargerLEDs_Init() -> ChargerLEDs_Set() / ChargerLEDs_Toggle() / ChargerLEDs_Clear()
 *
 * Gotchas:
 *  - Init leaves every LED off. Call it once, after HAL_Init() and SystemClock_Config().
 *  - Not thread-safe. Only one task should drive a given LED.
 *  - ELCON_LED_BLUE/RED/GREEN share PA0-PA2 with the platform PWM driver (RGB_LED.h). Don't use both.
 */
#include <stdbool.h>

typedef enum { ELCON_LED_OK, ELCON_LED_ERROR } elcon_led_status_t;

typedef enum {
    ELCON_LED_CHARGE = 0,
    ELCON_LED_FAULT,
    ELCON_LED_HEART,
    ELCON_LED_HV,
    ELCON_LED_DEBUG,
    ELCON_LED_BLUE,
    ELCON_LED_RED,
    ELCON_LED_GREEN,
    NUM_CHARGER_LEDS // number of LEDs in the enum
} elcon_led_t;

/** @brief Enables clocks and sets up all LED pins as outputs, off.
 *  @return elcon_led_ok, or elcon_led_error if a pin is on a port the driver can't clock. */
elcon_led_status_t ChargerLEDs_Init(void);

/** @brief Turns one LED on or off. 
 *  @return elcon_led_error if led is out of range. */
elcon_led_status_t ChargerLEDs_Set(elcon_led_t led, bool led_state);

/** @brief Toggles one LED.
 *  @return elcon_led_error if led is out of range. */
elcon_led_status_t ChargerLEDs_Toggle(elcon_led_t led);

/** @brief Turns all LEDs off. */
void ChargerLEDs_Clear(void);