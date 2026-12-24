/* App image: linked at 0x08006000, started by the bootloader.
 * Layout and region sizes are in flash_layout.ld. */

INCLUDE flash_layout.ld
REGION_ALIAS("FLASH", APP);
INCLUDE STM32G473XXx_sections.ld
