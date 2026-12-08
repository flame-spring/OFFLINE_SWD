/* ============================================================================
 * @file    drv_firmware.c
 * @brief   Driver 层 - 固件文件管理实现
 * @note    FatFs 的 f_read 会经 diskio 访问 SD 卡，调用前必须持锁（上层保证）。
 * ========================================================================== */
#include "drv_firmware.h"
#include "fatfs.h"      /* SDFatFS / SDPath，来自 CubeMX FatFs 应用 */
#include "sdio.h"       /* hsd：读 SDIO 错误码，定位卡初始化失败根因 */
#include "main.h"
#include "stdio.h"      /* printf：打印 FatFs 原始错误码，便于定位挂载失败原因 */

/* 模块静态状态 */
static FIL  s_file;      /* 当前固件文件对象 */
static uint8_t s_opened = 0U;   /* 文件是否打开 */

drv_fw_status_t drv_firmware_mount(void)
{
    printf("[DRV] SD detect PD3=%u (0=inserted)\r\n",
           (unsigned int)HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_3));
    /* MT=1 强制挂载，首次会经 diskio 初始化 SD 卡 */
    FRESULT fr = f_mount(&SDFatFS, SDPath, 1U);
    /* 打印 FatFs 原始错误码：
     *  0=FR_OK 成功 / 1=FR_DISK_ERR 磁盘底层错误 /
     *  3=FR_NOT_READY 卡没起来（硬件/初始化）/ 13=FR_NO_FILESYSTEM 非FAT32（exFAT等）
     */
    printf("[DRV] f_mount FRESULT = %d\r\n", (int)fr);
    if (fr != FR_OK)
    {
        /* 挂载失败时把 SDIO 底层错误码一起打出来：
         *  ErrorCode=0x4  -> SDMMC_ERROR_TIMEOUT，CMD 发出去卡没回应（供电/接线/卡座）
         *  ErrorCode=0x8  -> SDMMC_ERROR_RESPONSE_CRC，有回应但波形差（信号质量/上拉）
         *  ErrorCode=0x10 -> 电压不匹配（极少见）
         *  State=0x1(READY) 说明卡识别没走完，State=0x2/0x3 说明识别过了但读卡失败
         */
        printf("[DRV] SD ErrorCode=0x%08lX, State=%d\r\n",
               (unsigned long)hsd.ErrorCode, (int)hsd.State);
        return DRV_FW_UNMOUNT;
    }
    return DRV_FW_OK;
}

drv_fw_status_t drv_firmware_open(uint32_t *p_size)
{
    FRESULT fr;

    fr = f_open(&s_file, DRV_FW_FILENAME, FA_READ);
    if (fr != FR_OK)
    {
        return DRV_FW_NOFILE;
    }
    s_opened = 1U;
    if (p_size != (uint32_t *)0)
    {
        *p_size = (uint32_t)f_size(&s_file);
    }
    return DRV_FW_OK;
}

drv_fw_status_t drv_firmware_read(uint32_t offset, uint8_t *buf, uint32_t len, uint32_t *p_actual)
{
    FRESULT fr;
    UINT got = 0U;

    if (s_opened == 0U)
    {
        return DRV_FW_UNMOUNT;
    }

    /* 定位到指定偏移：f_lseek 按字节，F407 RAM 足够，无需精巧优化 */
    fr = f_lseek(&s_file, (FSIZE_t)offset);
    if (fr != FR_OK)
    {
        return DRV_FW_READERR;
    }

    fr = f_read(&s_file, buf, len, &got);
    if (fr != FR_OK)
    {
        return DRV_FW_READERR;
    }
    if (p_actual != (uint32_t *)0)
    {
        *p_actual = (uint32_t)got;
    }
    return DRV_FW_OK;
}

void drv_firmware_close(void)
{
    if (s_opened != 0U)
    {
        f_close(&s_file);
        s_opened = 0U;
    }
}
