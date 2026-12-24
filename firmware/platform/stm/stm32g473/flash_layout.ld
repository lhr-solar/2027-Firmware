/* Bootloader + app flash layout for STM32G473xE (512K flash, 128K RAM).
 * INCLUDEd by STM32G473XXx_BOOTLOADER.ld and STM32G473XXx_APP.ld so both images agree.
 *
 *   0x08000000  BOOTLOADER   24K  (pages 0-11)
 *   0x08006000  APP         486K  (pages 12-254)
 *   0x0807F800  METADATA      2K  (page 255)
 *
 * Boundaries are on 2K pages (dual-bank mode, the default DBANK=1) so erasing one
 * region never touches another. In single-bank mode (DBANK=0) pages are 4K and
 * METADATA would share a page with the end of APP.
 *
 * METADATA is its own page so it can be rewritten without erasing the app. Only
 * 24 B of it are used (20 B rounded up to a 64-bit flash doubleword). No image
 * links anything into it -- that would pad the .bin out to the end of flash. */

MEMORY
{
RAM (xrw)        : ORIGIN = 0x20000000, LENGTH = 128K
BOOTLOADER (rx)  : ORIGIN = 0x08000000, LENGTH = 24K
APP (rx)         : ORIGIN = 0x08006000, LENGTH = 486K
METADATA (r)     : ORIGIN = 0x0807F800, LENGTH = 2K
}

bootloader_flash_start = ORIGIN(BOOTLOADER);
bootloader_flash_end   = ORIGIN(BOOTLOADER) + LENGTH(BOOTLOADER);
app_flash_start        = ORIGIN(APP);
app_flash_end          = ORIGIN(APP) + LENGTH(APP);
metadata_flash_start   = ORIGIN(METADATA);
metadata_size          = 24;

ASSERT(ORIGIN(BOOTLOADER) + LENGTH(BOOTLOADER) == ORIGIN(APP), "flash layout: gap or overlap between BOOTLOADER and APP")
ASSERT(ORIGIN(APP) + LENGTH(APP) == ORIGIN(METADATA), "flash layout: gap or overlap between APP and METADATA")
ASSERT(ORIGIN(METADATA) + LENGTH(METADATA) == 0x08080000, "flash layout: METADATA must end at the end of flash")
ASSERT(ORIGIN(APP) % 0x800 == 0 && ORIGIN(METADATA) % 0x800 == 0, "flash layout: regions must start on a 2K page")
/* VTOR needs the vector table aligned to 512 B (118 vectors, rounded up to a power of 2) */
ASSERT(ORIGIN(APP) % 0x200 == 0, "flash layout: APP vector table must be 512 B aligned for VTOR")
