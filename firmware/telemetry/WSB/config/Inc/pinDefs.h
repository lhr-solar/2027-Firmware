/**
 * @file pinDefs.h
 * @brief Wheels Sensor Board (WSB) pin assignments.
 *
 * MCU: STM32G473CET6 (LQFP48)
 * Checked against references/stm32g473cet_lqfp48_alternate_functions.md
 */
#pragma once

// ---- Hall effect sensor (wheel RPM) ----

// Hall capture input: PA3 = TIM5_CH4 (AF2)
#define HALL_TIM_PORT          GPIOA
#define HALL_TIM_PIN           GPIO_PIN_3
#define HALL_TIM_AF            GPIO_AF2_TIM5
#define HALL_TIM_CHANNEL       TIM_CHANNEL_4
#define HALL_GPIO_PORT         GPIOA
#define HALL_GPIO_PIN          GPIO_PIN_4

// ---- RGB LED ----
#define RGB_LED_PORT           GPIOA
#define RGB_LED_RED_PIN        GPIO_PIN_0
#define RGB_LED_BLUE_PIN       GPIO_PIN_1
#define RGB_LED_GREEN_PIN      GPIO_PIN_2
#define RGB_LED_RED_AF         GPIO_AF1_TIM2
#define RGB_LED_BLUE_AF        GPIO_AF1_TIM2
#define RGB_LED_GREEN_AF       GPIO_AF1_TIM2
#define RGB_LED_RED_CHANNEL    TIM_CHANNEL_1
#define RGB_LED_BLUE_CHANNEL   TIM_CHANNEL_2
#define RGB_LED_GREEN_CHANNEL  TIM_CHANNEL_3

// ---- SPI for IMU ----
#define IMU_SPI_PORT           GPIOA
#define IMU_SPI_AF             GPIO_AF5_SPI1
#define IMU_SPI_SCK_PIN        GPIO_PIN_5
#define IMU_SPI_MISO_PIN       GPIO_PIN_6
#define IMU_SPI_MOSI_PIN       GPIO_PIN_7
#define IMU_SPI_CS_PORT        GPIOB
#define IMU_SPI_CS_PIN         GPIO_PIN_6

// ---- CAN ----
#define CAN_PORT               GPIOB
#define CAN_AF                 GPIO_AF11_FDCAN3
#define CAN_RX_PIN             GPIO_PIN_3
#define CAN_TX_PIN             GPIO_PIN_4

// ---- IMU interrupts ----
// PB0 = INT1, PB1 = INT2 (plain GPIO inputs, EXTI lines 0 and 1)
#define IMU_INT1_PORT          GPIOB
#define IMU_INT1_PIN           GPIO_PIN_0
#define IMU_INT2_PORT          GPIOB
#define IMU_INT2_PIN           GPIO_PIN_1

// ---- Blue status LEDs ----
// PB11 / PB13 / PB15 (plain GPIO outputs)
#define LED_HEARTBEAT_PORT     GPIOB   // blinks while the scheduler is alive
#define LED_HEARTBEAT_PIN      GPIO_PIN_11
#define LED_CAN_PORT           GPIOB   // toggles on each leader request handled
#define LED_CAN_PIN            GPIO_PIN_13
#define LED_HALL_PORT          GPIOB   // toggles on each hall pulse
#define LED_HALL_PIN           GPIO_PIN_15