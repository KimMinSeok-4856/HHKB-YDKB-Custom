#ifndef PSTORAGE_PL_H__
#define PSTORAGE_PL_H__

#include <stdint.h>
#include "nrf.h"

static __INLINE uint16_t pstorage_flash_page_size(void)
{
    return (uint16_t)NRF_FICR->CODEPAGESIZE;
}

#define PSTORAGE_FLASH_PAGE_SIZE     pstorage_flash_page_size()
#define PSTORAGE_FLASH_EMPTY_MASK    0xFFFFFFFF

#ifdef NRF51
#define BOOTLOADER_ADDRESS           (NRF_UICR->BOOTLOADERADDR)
#elif defined NRF52
#define BOOTLOADER_ADDRESS           (PSTORAGE_FLASH_EMPTY_MASK)
#endif

static __INLINE uint32_t pstorage_flash_page_end(void)
{
    uint32_t bootloader_addr = BOOTLOADER_ADDRESS;
    return ((bootloader_addr != PSTORAGE_FLASH_EMPTY_MASK) ?
            (bootloader_addr / PSTORAGE_FLASH_PAGE_SIZE) : NRF_FICR->CODESIZE);
}

#define PSTORAGE_FLASH_PAGE_END      pstorage_flash_page_end()
#define PSTORAGE_NUM_OF_PAGES        2
#define PSTORAGE_MIN_BLOCK_SIZE      0x0010
#define PSTORAGE_DATA_START_ADDR     ((PSTORAGE_FLASH_PAGE_END - PSTORAGE_NUM_OF_PAGES - 1) * PSTORAGE_FLASH_PAGE_SIZE)
#define PSTORAGE_DATA_END_ADDR       ((PSTORAGE_FLASH_PAGE_END - 1) * PSTORAGE_FLASH_PAGE_SIZE)
#define PSTORAGE_SWAP_ADDR           PSTORAGE_DATA_END_ADDR
#define PSTORAGE_MAX_BLOCK_SIZE      PSTORAGE_FLASH_PAGE_SIZE
#define PSTORAGE_CMD_QUEUE_SIZE      12

typedef uint32_t pstorage_block_t;

typedef struct
{
    uint32_t         module_id;
    pstorage_block_t block_id;
} pstorage_handle_t;

typedef uint16_t pstorage_size_t;

void pstorage_sys_event_handler(uint32_t sys_evt);

#endif // PSTORAGE_PL_H__
