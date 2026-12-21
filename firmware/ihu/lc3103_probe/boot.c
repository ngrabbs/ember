#include "probe.h"
#include "stm32g0xx_hal.h"

/* One LC3103-only page, outside the load image. No erase or option writes.
 * A separately provisioned header authorizes use of this page only. */
extern const volatile uint64_t _probe_boot[];
enum { SLOTS = 255 };
_Static_assert((SLOTS + 1) * sizeof(uint64_t) == FLASH_PAGE_SIZE, "boot page size");

static bool ecc_fault(void)
{
    return (FLASH->ECCR & (FLASH_ECCR_ECCC | FLASH_ECCR_ECCD)) ||
           (FLASH->ECC2R & (FLASH_ECC2R_ECCC | FLASH_ECC2R_ECCD));
}

static uint64_t marker(unsigned id)
{
    uint32_t word = 0x42510000u | id;
    return ((uint64_t)~word << 32) | word;
}

uint16_t reserve_boot(void)
{
    if ((uintptr_t)_probe_boot != 0x08003800u || FLASH_SIZE != 512u * 1024u ||
        !(FLASH->OPTR & FLASH_OPTR_nSWAP_BANK) || !(FLASH->CR & FLASH_CR_LOCK) ||
        ecc_fault()) return 0;
    uint64_t header = _probe_boot[0];
    unsigned series = (unsigned)(header >> 56);
    /* The first seven bytes in address order are ASCII BQ02SRC. */
    if ((header & 0x00ffffffffffffffULL) != 0x0043525332305142ULL ||
        !series || series == 0xff) return 0;
    unsigned base = series << 8;
    unsigned next = 0;
    for (unsigned slot = 1; slot <= SLOTS; ++slot) {
        uint64_t value = _probe_boot[slot];
        if (value == UINT64_MAX) {
            if (!next) next = slot;
        } else if (next || value != marker(base | slot)) return 0;
    }
    if (!next || ecc_fault() || _probe_boot[next] != UINT64_MAX) return 0;
    uint16_t id = base | next;
    if (HAL_FLASH_Unlock() != HAL_OK) return 0;
    HAL_StatusTypeDef rc = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,
                                             (uint32_t)&_probe_boot[next], marker(id));
    if (HAL_FLASH_Lock() != HAL_OK || rc != HAL_OK || _probe_boot[next] != marker(id) ||
        ecc_fault()) return 0;
    return id;
}
