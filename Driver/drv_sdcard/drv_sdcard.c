/* ============================================================================
 * @file    drv_sdcard.c
 * @brief   Driver 层 - SD 卡驱动封装实现
 * @note    互斥锁用关中断的原子 test-and-set 实现，保证 USB 中断上下文与主循环
 *          之间不会同时拿到锁。所有等待都带超时，杜绝拔卡死机。
 * ========================================================================== */
#include "drv_sdcard.h"
#include "sdio.h"           /* hsd，来自 Core/Inc */
#include "bsp_driver_sd.h"  /* BSP_SD_* 底层接口 */
#include "hal_delay.h"

/* 独占锁：0=空闲，1=被占用。volatile 保证中断与主循环间可见 */
static volatile uint8_t s_sd_locked = 0U;

void drv_sdcard_init(void)
{
    s_sd_locked = 0U;
}

uint8_t drv_sdcard_lock(void)
{
    uint8_t got;
    uint32_t primask;

    /* test-and-set 必须在关中断下完成，否则 USB 中断可能插进来重复拿锁 */
    primask = __get_PRIMASK();
    __disable_irq();
    if (s_sd_locked == 0U)
    {
        s_sd_locked = 1U;
        got = 1U;
    }
    else
    {
        got = 0U;
    }
    if (primask == 0U)
    {
        __enable_irq();
    }
    return got;
}

void drv_sdcard_unlock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    s_sd_locked = 0U;
    if (primask == 0U)
    {
        __enable_irq();
    }
}

uint8_t drv_sdcard_is_locked(void)
{
    return s_sd_locked;
}

uint8_t drv_sdcard_is_present(void)
{
    return (BSP_SD_IsDetected() == SD_PRESENT) ? 1U : 0U;
}

drv_sd_status_t drv_sdcard_read_blocks(uint8_t *buf, uint32_t blk_addr,
                                       uint16_t blk_len, uint32_t timeout_ms)
{
    uint32_t tick;

    if (drv_sdcard_is_present() == 0U)
    {
        return DRV_SD_NOCARD;
    }
    if (HAL_SD_ReadBlocks(&hsd, buf, blk_addr, blk_len, timeout_ms) != HAL_OK)
    {
        return DRV_SD_ERROR;
    }

    /* 原代码是 while(GetCardState != TRANSFER){} 死循环，换成带超时的轮询 */
    tick = HAL_GetTick();
    while (HAL_SD_GetCardState(&hsd) != HAL_SD_CARD_TRANSFER)
    {
        if ((HAL_GetTick() - tick) >= timeout_ms)
        {
            return DRV_SD_TIMEOUT;
        }
    }
    return DRV_SD_OK;
}

drv_sd_status_t drv_sdcard_write_blocks(const uint8_t *buf, uint32_t blk_addr,
                                        uint16_t blk_len, uint32_t timeout_ms)
{
    uint32_t tick;

    if (drv_sdcard_is_present() == 0U)
    {
        return DRV_SD_NOCARD;
    }
    if (HAL_SD_WriteBlocks(&hsd, (uint8_t *)buf, blk_addr, blk_len, timeout_ms) != HAL_OK)
    {
        return DRV_SD_ERROR;
    }

    tick = HAL_GetTick();
    while (HAL_SD_GetCardState(&hsd) != HAL_SD_CARD_TRANSFER)
    {
        if ((HAL_GetTick() - tick) >= timeout_ms)
        {
            return DRV_SD_TIMEOUT;
        }
    }
    return DRV_SD_OK;
}

drv_sd_status_t drv_sdcard_get_capacity(uint32_t *p_block_num, uint16_t *p_block_size)
{
    HAL_SD_CardInfoTypeDef info;

    if (HAL_SD_GetCardInfo(&hsd, &info) != HAL_OK)
    {
        return DRV_SD_ERROR;
    }
    if (p_block_num != (uint32_t *)0)
    {
        *p_block_num = info.LogBlockNbr;
    }
    if (p_block_size != (uint16_t *)0)
    {
        *p_block_size = (uint16_t)info.LogBlockSize;
    }
    return DRV_SD_OK;
}
