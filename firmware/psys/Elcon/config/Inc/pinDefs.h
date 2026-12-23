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
#define LED_CHARGE_PORT GPIOB // PB4
#define LED_CHARGE_PIN  GPIO_PIN_4
#define LED_FAULT_PORT  GPIOB // PB5
#define LED_FAULT_PIN   GPIO_PIN_5
#define LED_HEART_PORT  GPIOB // PB6
#define LED_HEART_PIN   GPIO_PIN_6
#define LED_HV_PORT     GPIOB // PB7
#define LED_HV_PIN      GPIO_PIN_7

// MCU debug leds
#define LED_DEBUG_PORT GPIOC // PC15
#define LED_DEBUG_PIN  GPIO_PIN_15
#define LED_BLUE_PORT  GPIOA // PA0  (BLUE_LED)
#define LED_BLUE_PIN   GPIO_PIN_0
#define LED_RED_PORT   GPIOA // PA1  (RED_LED)
#define LED_RED_PIN    GPIO_PIN_1
#define LED_GREEN_PORT GPIOA // PA2  (GREEN_LED)
#define LED_GREEN_PIN  GPIO_PIN_2