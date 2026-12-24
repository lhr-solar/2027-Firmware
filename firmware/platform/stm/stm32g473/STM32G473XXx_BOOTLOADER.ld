/* Bootloader image: linked at 0x08000000, the reset vector. Must fit in 24K.
 * Layout and region sizes are in flash_layout.ld. */

INCLUDE flash_layout.ld
REGION_ALIAS("FLASH", BOOTLOADER);
INCLUDE STM32G473XXx_sections.ld
