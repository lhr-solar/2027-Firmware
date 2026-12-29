#pragma once
/**
 * @file pinDefs.h
 * @brief Pin definitions for the Elcon charger board.
 *
 * MCU: STM32G473CET6 (LQFP48). Pins checked against
 * references/stm32g473cet_lqfp48_alternate_functions.md (plain GPIO outputs).
 */
#include "stm32g4xx_hal.h"

typedef struct {
    GPIO_TypeDef* port;
    uint16_t pin;
} gpio_pin_t;

// Fault LEDS
// PB4
#define LED_CHARGE_PORT GPIOB
#define LED_CHARGE_PIN  GPIO_PIN_4
// PB5
#define LED_FAULT_PORT GPIOB
#define LED_FAULT_PIN  GPIO_PIN_5
// PB6
#define LED_HEART_PORT GPIOB
#define LED_HEART_PIN  GPIO_PIN_6
// PB7
#define LED_HV_PORT GPIOB
#define LED_HV_PIN  GPIO_PIN_7

// MCU debug ledsS
// PC15
#define LED_DEBUG_PORT GPIOC
#define LED_DEBUG_PIN  GPIO_PIN_15
// PA0
#define LED_BLUE_PORT RGB_LED_DEFAULT_PORT
#define LED_BLUE_PIN  RGB_LED_DEFAULT_BLUE_PIN
// PA1
#define LED_RED_PORT RGB_LED_DEFAULT_PORT
#define LED_RED_PIN  RGB_LED_DEFAULT_RED_PIN
// PA2
#define LED_GREEN_PORT RGB_LED_DEFAULT_PORT
#define LED_GREEN_PIN  RGB_LED_DEFAULT_GREEN_PIN