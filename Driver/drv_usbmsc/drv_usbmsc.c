/* ============================================================================
 * @file    drv_usbmsc.c
 * @brief   Driver 层 - USB MSC 大容量存储桥接实现
 * @note    MSC 回调跑在 USB 中断上下文，所以：
 *          1) 用阻塞版 HAL_SD_ReadBlocks，不等信号量；
 *          2) 访问前检查 drv_sdcard 独占锁——烧录期间 App 持锁，这里直接回 FAIL，
 *             让 PC 停止读写，从根上避免 MSC 与 FatFs 抢 hsd（审查报告高危项）。
 * ========================================================================== */
#include "drv_usbmsc.h"
#include "drv_sdcard.h"
#include "bsp_driver_sd.h"
#include "sdio.h"

/* USB callbacks update these counters; the foreground prints snapshots. */
static volatile drv_msc_diag_t s_diag;

void drv_msc_get_diag(drv_msc_diag_t *diag)
{
    uint32_t primask;

    if (diag == (drv_msc_diag_t *)0)
    {
        return;
    }
    primask = __get_PRIMASK();
    __disable_irq();
    diag->capacity_calls = s_diag.capacity_calls;
    diag->capacity_failures = s_diag.capacity_failures;
    diag->read_calls = s_diag.read_calls;
    diag->read_failures = s_diag.read_failures;
    diag->lba0_reads = s_diag.lba0_reads;
    diag->lba0_signature = s_diag.lba0_signature;
    diag->last_read_lba = s_diag.last_read_lba;
    diag->last_sd_error = s_diag.last_sd_error;
    diag->last_read_status = s_diag.last_read_status;
    if (primask == 0U)
    {
        __enable_irq();
    }
}

int8_t drv_msc_init(void)
{
    /* SD is initialized before USB starts; only check media presence here. */
    return (drv_sdcard_is_present() != 0U) ? DRV_MSC_OK : DRV_MSC_FAIL;
}

int8_t drv_msc_get_capacity(uint32_t *block_num, uint16_t *block_size)
{
    s_diag.capacity_calls++;
    if (drv_sdcard_get_capacity(block_num, block_size) != DRV_SD_OK)
    {
        s_diag.capacity_failures++;
        return DRV_MSC_FAIL;
    }
    return DRV_MSC_OK;
}

int8_t drv_msc_is_ready(void)
{
    /* 卡被 App 独占（烧录中）时告诉 PC 介质未就绪，阻断一切读写请求 */
    if (drv_sdcard_is_locked() != 0U)
    {
        return DRV_MSC_FAIL;
    }
    return (BSP_SD_GetCardState() == MSD_OK) ? DRV_MSC_OK : DRV_MSC_FAIL;
}

int8_t drv_msc_is_write_protected(void)
{
    return DRV_MSC_OK;   /* 不写保护 */
}

int8_t drv_msc_read(uint8_t *buf, uint32_t blk_addr, uint16_t blk_len)
{
    drv_sd_status_t status;

    s_diag.read_calls++;
    /* 烧录期间拒绝对卡的任何访问，避免与 FatFs 撞车 */
    if (drv_sdcard_is_locked() != 0U)
    {
        s_diag.read_failures++;
        s_diag.last_read_lba = blk_addr;
        s_diag.last_read_status = (uint8_t)DRV_SD_BUSY;
        return DRV_MSC_FAIL;
    }
    status = drv_sdcard_read_blocks(buf, blk_addr, blk_len, 1000U);
    if (status != DRV_SD_OK)
    {
        s_diag.read_failures++;
        s_diag.last_read_lba = blk_addr;
        s_diag.last_read_status = (uint8_t)status;
        s_diag.last_sd_error = hsd.ErrorCode;
        return DRV_MSC_FAIL;
    }
    if ((blk_addr == 0U) && (blk_len != 0U) &&
        (buf != (uint8_t *)0))
    {
        s_diag.lba0_reads++;
        s_diag.lba0_signature = (uint16_t)buf[510U] |
                                ((uint16_t)buf[511U] << 8U);
    }
    return DRV_MSC_OK;
}

int8_t drv_msc_write(uint8_t *buf, uint32_t blk_addr, uint16_t blk_len)
{
    if (drv_sdcard_is_locked() != 0U)
    {
        return DRV_MSC_FAIL;
    }
    if (drv_sdcard_write_blocks(buf, blk_addr, blk_len, 1000U) != DRV_SD_OK)
    {
        return DRV_MSC_FAIL;
    }
    return DRV_MSC_OK;
}
