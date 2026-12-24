#pragma once
/**
 * @file ChargerLEDs.h
 * @brief Driver for the Elcon charger board's LEDs (the "C" in CLED is for Charger).
 *
 * Call order: ChargerLEDs_Init() -> ChargerLEDs_Set() / ChargerLEDs_Toggle() / ChargerLEDs_Clear()
 *
 * Gotchas:
 *  - Init leaves every LED off. Call it once, after HAL_Init() and SystemClock_Config().
 *  - Not thread-safe. Only one task should drive a given LED.
 *  - CLED_DEBUG (PC15) only works as a GPIO if no 32 kHz crystal is fitted.
 *  - CLED_BLUE/RED/GREEN share PA0-PA2 with the platform PWM driver (RGB_LED.h). Don't use both.
 */
#include <stdbool.h>

// c in cled stands for charger not color

typedef enum { CLED_OK, CLED_ERROR } cled_status_t;

typedef enum {
    CLED_CHARGE = 0,
    CLED_FAULT,
    CLED_HEART,
    CLED_HV,
    CLED_DEBUG,
    CLED_BLUE,
    CLED_RED,
    CLED_GREEN,
    CLED_COUNT // number of LEDs in the enum
} cled_t;

/** @brief Enables clocks and sets up all LED pins as outputs, off.
 *  @return CLED_OK, or CLED_ERROR if a pin is on a port the driver can't clock. */
cled_status_t ChargerLEDs_Init(void);

/** @brief Turns one LED on or off. @return CLED_ERROR if led is out of range. */
cled_status_t ChargerLEDs_Set(cled_t led, bool on);

/** @brief Toggles one LED. @return CLED_ERROR if led is out of range. */
cled_status_t ChargerLEDs_Toggle(cled_t led);

/** @brief Turns all LEDs off. */
void ChargerLEDs_Clear(void);