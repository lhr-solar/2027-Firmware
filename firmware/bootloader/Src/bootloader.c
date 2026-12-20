#include "bootloader.h"
#include "stm32g4xx_hal.h"

/* test a dummy jump */
void bootloader_jump_to_app(void) {
    HAL_GPIO_WritePin(BOOTLOADER_LED_PORT, BOOTLOADER_LED_PIN, GPIO_PIN_RESET);
    // reset enabled periphs
    HAL_DeInit();
    ((void (*)(void))app_flash_start[1])();

    while (1) {
    }
}

int main(void) {
    HAL_Init();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef led_config = {
        .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL,
        .Pin = BOOTLOADER_LED_PIN,
    };
    HAL_GPIO_Init(BOOTLOADER_LED_PORT, &led_config);
    HAL_GPIO_WritePin(BOOTLOADER_LED_PORT, BOOTLOADER_LED_PIN, GPIO_PIN_SET);

    // will delete ltr just testing a forced swap
    HAL_Delay(1000);

    bootloader_jump_to_app();
}
