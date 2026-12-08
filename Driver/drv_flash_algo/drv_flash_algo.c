/* STM32F103 medium-density Flash programming through the SWD MEM-AP. */
#include "drv_flash_algo.h"
#include "stm32f4xx_hal.h"

static const drv_flash_algo_t s_f103_algo =
{
    "STM32F103C8T6",
    0x0FFFFFFFUL,
    0x0BA01477UL,
    0x08000000UL,
    0x00010000UL,
    0x400UL
};
static uint8_t s_flash_stage = 0U;

uint8_t drv_flash_last_stage(void)
{
    return s_flash_stage;
}

const drv_flash_algo_t *drv_flash_find_algo(uint32_t idcode)
{
    if ((idcode & s_f103_algo.idcode_mask) == s_f103_algo.idcode_value)
    {
        return &s_f103_algo;
    }
    return (const drv_flash_algo_t *)0;
}

#define F103_DHCSR        (0xE000EDF0UL)
#define F103_DHCSR_KEY    (0xA05F0000UL)
#define F103_DHCSR_HALT   (0x00000003UL)
#define F103_DHCSR_HALTED (0x00020000UL)
#define F103_HALT_TIMEOUT_MS (100U)
#define F103_AIRCR        (0xE000ED0CUL)
#define F103_AIRCR_RESET  (0x05FA0004UL)

static drv_swd_status_t halt_target(void)
{
    uint32_t start = HAL_GetTick();
    uint32_t dhcsr;
    drv_swd_status_t st;

    st = drv_swd_write_mem32(F103_DHCSR,
                              F103_DHCSR_KEY | F103_DHCSR_HALT);
    if (st != DRV_SWD_OK) { return st; }
    do
    {
        st = drv_swd_read_mem32(F103_DHCSR, &dhcsr);
        if (st != DRV_SWD_OK) { return st; }
        if ((dhcsr & F103_DHCSR_HALTED) != 0U) { return DRV_SWD_OK; }
    } while ((HAL_GetTick() - start) < F103_HALT_TIMEOUT_MS);
    return DRV_SWD_ERR_TIMEOUT;
}

#define F103_FLASH_KEYR      (0x40022004UL)
#define F103_FLASH_SR        (0x4002200CUL)
#define F103_FLASH_CR        (0x40022010UL)
#define F103_FLASH_AR        (0x40022014UL)
#define F103_FLASH_KEY1      (0x45670123UL)
#define F103_FLASH_KEY2      (0xCDEF89ABUL)
#define F103_FLASH_SR_BSY    (1UL << 0)
#define F103_FLASH_SR_ERRORS ((1UL << 2) | (1UL << 4))
#define F103_FLASH_SR_CLEAR  (F103_FLASH_SR_ERRORS | (1UL << 5))
#define F103_FLASH_CR_PG     (1UL << 0)
#define F103_FLASH_CR_PER    (1UL << 1)
#define F103_FLASH_CR_STRT   (1UL << 6)
#define F103_FLASH_CR_LOCK   (1UL << 7)
#define F103_FLASH_TIMEOUT_MS (1000U)
#define F103_SRAM_BASE (0x20000000UL)
#define F103_SRAM_END  (0x20005000UL)

static uint32_t image_word(const uint8_t *image)
{
    return (uint32_t)image[0] | ((uint32_t)image[1] << 8U) |
           ((uint32_t)image[2] << 16U) | ((uint32_t)image[3] << 24U);
}

static uint8_t image_is_f103(const drv_flash_algo_t *algo,
                              const uint8_t *image, uint32_t size)
{
    uint32_t sp;
    uint32_t reset;

    if (size < 8U) { return 0U; }
    sp = image_word(image);
    reset = image_word(image + 4U);
    if ((sp < F103_SRAM_BASE) || (sp > F103_SRAM_END) ||
        ((sp & 7U) != 0U))
    {
        return 0U;
    }
    if (((reset & 1U) == 0U) ||
        ((reset & ~1UL) < algo->flash_base) ||
        ((reset & ~1UL) >= algo->flash_base + algo->flash_size))
    {
        return 0U;
    }
    return 1U;
}

static drv_swd_status_t flash_wait_ready(void)
{
    uint32_t start = HAL_GetTick();
    uint32_t sr;
    drv_swd_status_t st;

    do
    {
        st = drv_swd_read_mem32(F103_FLASH_SR, &sr);
        if (st != DRV_SWD_OK) { return st; }
        if ((sr & F103_FLASH_SR_BSY) == 0U)
        {
            return ((sr & F103_FLASH_SR_ERRORS) == 0U) ?
                   DRV_SWD_OK : DRV_SWD_ERR_VERIFY;
        }
    } while ((HAL_GetTick() - start) < F103_FLASH_TIMEOUT_MS);
    return DRV_SWD_ERR_TIMEOUT;
}

static drv_swd_status_t flash_unlock(void)
{
    uint32_t cr;
    drv_swd_status_t st = drv_swd_read_mem32(F103_FLASH_CR, &cr);
    if (st != DRV_SWD_OK) { return st; }
    if ((cr & F103_FLASH_CR_LOCK) == 0U) { return DRV_SWD_OK; }
    st = drv_swd_write_mem32(F103_FLASH_KEYR, F103_FLASH_KEY1);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_write_mem32(F103_FLASH_KEYR, F103_FLASH_KEY2);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_read_mem32(F103_FLASH_CR, &cr);
    if (st != DRV_SWD_OK) { return st; }
    return ((cr & F103_FLASH_CR_LOCK) == 0U) ?
           DRV_SWD_OK : DRV_SWD_ERR_VERIFY;
}

static drv_swd_status_t flash_erase_page(uint32_t addr)
{
    drv_swd_status_t st;

    st = drv_swd_write_mem32(F103_FLASH_SR, F103_FLASH_SR_CLEAR);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_write_mem32(F103_FLASH_CR, F103_FLASH_CR_PER);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_write_mem32(F103_FLASH_AR, addr);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_write_mem32(F103_FLASH_CR,
                              F103_FLASH_CR_PER | F103_FLASH_CR_STRT);
    if (st != DRV_SWD_OK) { return st; }
    st = flash_wait_ready();
    if (st != DRV_SWD_OK) { return st; }
    return drv_swd_write_mem32(F103_FLASH_CR, 0U);
}

static drv_swd_status_t flash_program_halfword(uint32_t addr, uint16_t data)
{
    drv_swd_status_t st;

    st = drv_swd_write_mem16(addr, data);
    if (st != DRV_SWD_OK) { return st; }
    return flash_wait_ready();
}

static drv_swd_status_t flash_verify(const drv_flash_algo_t *algo,
                                      const uint8_t *image,
                                      uint32_t image_size)
{
    uint32_t offset;
    uint32_t actual;
    uint32_t expected;
    uint32_t k;
    drv_swd_status_t st;

    for (offset = 0U; offset < image_size; offset += 4U)
    {
        expected = 0xFFFFFFFFUL;
        for (k = 0U; (k < 4U) && (offset + k < image_size); k++)
        {
            expected &= ~(0xFFUL << (k * 8U));
            expected |= (uint32_t)image[offset + k] << (k * 8U);
        }
        st = drv_swd_read_mem32(algo->flash_base + offset, &actual);
        if (st != DRV_SWD_OK) { return st; }
        if (actual != expected) { return DRV_SWD_ERR_VERIFY; }
    }
    return DRV_SWD_OK;
}

drv_swd_status_t drv_flash_program(const drv_flash_algo_t *algo,
                                   const uint8_t *image, uint32_t image_size)
{
    uint32_t offset;
    uint16_t halfword;
    drv_swd_status_t st;

    s_flash_stage = 0U;
    if ((algo == (const drv_flash_algo_t *)0) ||
        (image == (const uint8_t *)0) || (image_size == 0U))
    {
        return DRV_SWD_ERR_NOTINIT;
    }
    if ((algo->page_size == 0U) || (image_size > algo->flash_size) ||
        (image_is_f103(algo, image, image_size) == 0U))
    {
        return DRV_SWD_ERR_VERIFY;
    }
    s_flash_stage = 1U;
    st = halt_target();
    if (st != DRV_SWD_OK) { return st; }
    st = flash_wait_ready();
    if (st != DRV_SWD_OK) { return st; }
    s_flash_stage = 2U;
    st = flash_unlock();
    if (st != DRV_SWD_OK) { goto cleanup; }
    st = drv_swd_write_mem32(F103_FLASH_CR, 0U);
    if (st != DRV_SWD_OK) { goto cleanup; }

    for (offset = 0U; offset < image_size; offset += algo->page_size)
    {
        s_flash_stage = 3U;
        st = flash_erase_page(algo->flash_base + offset);
        if (st != DRV_SWD_OK) { goto cleanup; }
    }
    /* The F103 controller accepts consecutive halfwords with PG held high. */
    st = drv_swd_write_mem32(F103_FLASH_SR, F103_FLASH_SR_CLEAR);
    if (st != DRV_SWD_OK) { goto cleanup; }
    st = drv_swd_write_mem32(F103_FLASH_CR, F103_FLASH_CR_PG);
    if (st != DRV_SWD_OK) { goto cleanup; }
    for (offset = 0U; offset < image_size; offset += 2U)
    {
        s_flash_stage = 4U;
        halfword = image[offset];
        halfword |= (uint16_t)((offset + 1U < image_size) ?
                    image[offset + 1U] : 0xFFU) << 8U;
        st = flash_program_halfword(algo->flash_base + offset, halfword);
        if (st != DRV_SWD_OK) { goto cleanup; }
    }
    st = drv_swd_write_mem32(F103_FLASH_CR, 0U);
    if (st != DRV_SWD_OK) { goto cleanup; }
    s_flash_stage = 5U;
    st = flash_verify(algo, image, image_size);
cleanup:
    if (st == DRV_SWD_OK) { s_flash_stage = 6U; }
    if (drv_swd_write_mem32(F103_FLASH_CR, 0U) != DRV_SWD_OK)
    {
        return (st == DRV_SWD_OK) ? DRV_SWD_ERR_ACK : st;
    }
    if (drv_swd_write_mem32(F103_FLASH_CR,
                             F103_FLASH_CR_LOCK) != DRV_SWD_OK)
    {
        return (st == DRV_SWD_OK) ? DRV_SWD_ERR_ACK : st;
    }
    if (st == DRV_SWD_OK)
    {
        st = drv_swd_write_mem32(F103_AIRCR, F103_AIRCR_RESET);
    }
    if (st == DRV_SWD_OK) { s_flash_stage = 0U; }
    return st;
}
