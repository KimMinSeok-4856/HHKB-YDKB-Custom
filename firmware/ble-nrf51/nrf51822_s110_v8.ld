/* Linker script for YDKB HHKB BLE nRF51822 xxAC (256KB Flash / 32KB RAM)
 * Compatible with stock Adafruit Bluefruit LE S110 v8.0.0 SoftDevice + Legacy DFU Bootloader
 * Verified against blefriend32_s110_xxac_0_8_2_230510_blefriend32.hex:
 *   - App Flash Start: 0x00018000
 *   - Initial SP (MSP): 0x20008000
 */

SEARCH_DIR(.)
GROUP(-lgcc -lc -lnosys)

MEMORY
{
  FLASH (rx) : ORIGIN = 0x00018000, LENGTH = 0x24000 /* 144 KB (0x18000 .. 0x3BFFF, bootloader at 0x3C000) */
  RAM (rwx)  : ORIGIN = 0x20002000, LENGTH = 0x6000  /* 24 KB (0x20002000 .. 0x20007FFF, S110 uses 8KB) */
}

SECTIONS
{
  .fs_data :
  {
    PROVIDE(__start_fs_data = .);
    KEEP(*(.fs_data))
    PROVIDE(__stop_fs_data = .);
  } > RAM
} INSERT AFTER .data;

INCLUDE "nrf5x_common.ld"
