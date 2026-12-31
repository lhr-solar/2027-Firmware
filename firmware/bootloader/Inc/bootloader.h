#pragma once

#include <stdint.h>

// green on rgb led
#define BOOTLOADER_LED_PIN  GPIO_PIN_2
#define BOOTLOADER_LED_PORT GPIOA

// reference to start of app flash from linker
extern const uint32_t app_flash_start[];
