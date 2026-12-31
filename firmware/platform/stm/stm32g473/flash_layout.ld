/* Bootloader + app flash layout for STM32G473xE (512K flash, 128K RAM).
 * INCLUDEd by STM32G473XXx_BOOTLOADER.ld and STM32G473XXx_APP.ld so both images agree.
 *
 * Both 256K banks have the same layout:
 *
 *                ACTIVE       INACTIVE (BANK2_*)
 *   BOOTLOADER   0x08000000   0x08040000    24K  (pages 0-11)
 *   APP          0x08006000   0x08046000   230K  (pages 12-126)
 *   METADATA     0x0803F800   0x0807F800     2K  (page 127)
 *
 * Images are always linked at the ACTIVE addresses. When the banks are swapped
 * (FB_MODE / BFB2) the hardware maps bank 2 at 0x08000000, so the same binary runs
 * from either bank. BANK2_* is where the inactive bank is written.
 *
 * Needs dual-bank mode (DBANK=1, the default): 2K pages, and erasing one region
 * never touches another.
 *
 * METADATA is its own page so it can be rewritten without erasing the app. Only
 * 24 B of it are used (20 B rounded up to a 64-bit flash doubleword). No image
 * links anything into it -- that would pad the .bin out to the end of the bank. */

MEMORY
{
RAM (xrw)              : ORIGIN = 0x20000000, LENGTH = 128K
/* active bank: every image is linked here */
BOOTLOADER (rx)        : ORIGIN = 0x08000000, LENGTH = 24K
APP (rx)               : ORIGIN = 0x08006000, LENGTH = 230K
METADATA (r)           : ORIGIN = 0x0803F800, LENGTH = 2K
/* inactive bank: same layout, only written to */
BANK2_BOOTLOADER (rx)  : ORIGIN = 0x08040000, LENGTH = 24K
BANK2_APP (rx)         : ORIGIN = 0x08046000, LENGTH = 230K
BANK2_METADATA (r)     : ORIGIN = 0x0807F800, LENGTH = 2K
}

/* active bank */
bootloader_flash_start = ORIGIN(BOOTLOADER);
bootloader_flash_end   = ORIGIN(BOOTLOADER) + LENGTH(BOOTLOADER);
app_flash_start        = ORIGIN(APP);
app_flash_end          = ORIGIN(APP) + LENGTH(APP);
metadata_flash_start   = ORIGIN(METADATA);
metadata_size          = 24;

/* inactive bank */
bank2_bootloader_flash_start = ORIGIN(BANK2_BOOTLOADER);
bank2_bootloader_flash_end   = ORIGIN(BANK2_BOOTLOADER) + LENGTH(BANK2_BOOTLOADER);
bank2_app_flash_start        = ORIGIN(BANK2_APP);
bank2_app_flash_end          = ORIGIN(BANK2_APP) + LENGTH(BANK2_APP);
bank2_metadata_flash_start   = ORIGIN(BANK2_METADATA);

ASSERT(ORIGIN(BOOTLOADER) + LENGTH(BOOTLOADER) == ORIGIN(APP), "flash layout: gap or overlap between BOOTLOADER and APP")
ASSERT(ORIGIN(APP) + LENGTH(APP) == ORIGIN(METADATA), "flash layout: gap or overlap between APP and METADATA")
ASSERT(ORIGIN(METADATA) + LENGTH(METADATA) == 0x08040000, "flash layout: METADATA must end at the end of bank 1")
ASSERT(ORIGIN(APP) % 0x800 == 0 && ORIGIN(METADATA) % 0x800 == 0, "flash layout: regions must start on a 2K page")
/* bank 2 must mirror bank 1, or an image would not run after a swap */
ASSERT(ORIGIN(BANK2_BOOTLOADER) == ORIGIN(BOOTLOADER) + 256K && LENGTH(BANK2_BOOTLOADER) == LENGTH(BOOTLOADER), "flash layout: BOOTLOADER differs between banks")
ASSERT(ORIGIN(BANK2_APP) == ORIGIN(APP) + 256K && LENGTH(BANK2_APP) == LENGTH(APP), "flash layout: APP differs between banks")
ASSERT(ORIGIN(BANK2_METADATA) == ORIGIN(METADATA) + 256K && LENGTH(BANK2_METADATA) == LENGTH(METADATA), "flash layout: METADATA differs between banks")
/* VTOR needs the vector table aligned to 512 B (118 vectors, rounded up to a power of 2) */
ASSERT(ORIGIN(APP) % 0x200 == 0, "flash layout: APP vector table must be 512 B aligned for VTOR")
