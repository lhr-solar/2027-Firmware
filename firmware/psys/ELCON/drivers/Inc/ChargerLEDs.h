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

typedef enum { ELCON_LED_OK, ELCON_LED_ERROR } ELCON_LED_status_t;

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
} ELCON_LED_t;

/** @brief Enables clocks and sets up all LED pins as outputs, off.
 *  @return ELCON_LED_LED_OK, or ELCON_LED_ERROR if a pin is on a port the driver can't clock. */
ELCON_LED_status_t ChargerLEDs_Init(void);

/** @brief Turns one LED on or off. 
 *  @return ELCON_LED_ERROR if led is out of range. */
ELCON_LED_status_t ChargerLEDs_Set(ELCON_LED_t led, bool led_state);

/** @brief Toggles one LED.
 *  @return ELCON_LED_ERROR if led is out of range. */
ELCON_LED_status_t ChargerLEDs_Toggle(ELCON_LED_t led);

/** @brief Turns all LEDs off. */
void ChargerLEDs_Clear(void);