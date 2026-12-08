/* ============================================================================
 * @file    drv_firmware.h
 * @brief   Driver 层 - 固件文件管理（FatFs 读 FW.BIN）
 * @note    负责：挂载/卸载、定位 TF 卡根目录的固件文件、分块读出到 RAM。
 *          文件访问期间需由上层持有 SD 卡独占锁，避免与 USB MSC 冲突。
 * ========================================================================== */
#ifndef __DRV_FIRMWARE_H
#define __DRV_FIRMWARE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 固件默认文件名（8.3 短名，_USE_LFN=0 也支持） */
#define DRV_FW_FILENAME  "FW.BIN"
/* 单次读取块大小（字节），决定了 RAM 缓冲需求 */
#define DRV_FW_CHUNK_SIZE (512U)

/* 固件操作结果 */
typedef enum
{
    DRV_FW_OK       = 0U,
    DRV_FW_NOFILE   = 1U,   /* 找不到固件文件 */
    DRV_FW_TOOBIG   = 2U,   /* 超过目标 Flash 容量 */
    DRV_FW_READERR  = 3U,   /* 读文件出错 */
    DRV_FW_UNMOUNT  = 4U    /* 文件系统未挂载 */
} drv_fw_status_t;

/**
 * @brief  挂载 TF 卡文件系统（系统上电调用一次）
 */
drv_fw_status_t drv_firmware_mount(void);

/**
 * @brief  打开固件文件并报告大小
 * @param  p_size: 输出固件字节数
 */
drv_fw_status_t drv_firmware_open(uint32_t *p_size);

/**
 * @brief  从当前固件文件读取一段数据
 * @param  offset: 文件内偏移（字节）
 * @param  buf: 接收缓冲
 * @param  len: 期望长度
 * @param  p_actual: 输出实际读到字节数
 */
drv_fw_status_t drv_firmware_read(uint32_t offset, uint8_t *buf, uint32_t len, uint32_t *p_actual);

/**
 * @brief  关闭固件文件
 */
void drv_firmware_close(void);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_FIRMWARE_H */
