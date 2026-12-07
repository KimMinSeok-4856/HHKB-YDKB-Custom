#ifndef BOARD_YDKB_H__
#define BOARD_YDKB_H__

#include "nrf_sdm.h"
#include "nrf_adc.h"

/* Verified from disassembly of stock ydkb_nrf51_0.8.2t.bin (0x1CC68..0x1CC7A) */
#define YDKB_UART_RX_PIN    11  /* P0.11 */
#define YDKB_UART_TX_PIN     9  /* P0.09 */
#define YDKB_UART_RTS_PIN    8  /* P0.08 */
#define YDKB_UART_CTS_PIN   10  /* P0.10 */

/* Verified from disassembly of softdevice_handler_init call (0x1CC3E: movs r0, #9) */
#define YDKB_LFCLK_SOURCE   NRF_CLOCK_LFCLKSRC_RC_250_PPM_250MS_CALIBRATION

/* YDKB AT+HWADC=6 battery sense input */
#define YDKB_BATT_ADC_INPUT NRF_ADC_CONFIG_INPUT_6

/* Multi-pairing slot configuration */
#define BLE_SLOT_COUNT      4

/* Legacy Nordic DFU bootloader magic value in NRF_POWER->GPREGRET */
#define BOOTLOADER_DFU_START 0xB1

#endif // BOARD_YDKB_H__
