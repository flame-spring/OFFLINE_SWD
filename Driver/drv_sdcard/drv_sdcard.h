/* ============================================================================
 * @file    drv_sdcard.h
 * @brief   Driver 层 - SD 卡驱动封装（含 USB MSC / FatFs 互斥锁）
 * @note    解决审查报告里的高危项：USB MSC 中断回调和主循环 FatFs 同时访问 hsd。
 *          本层提供统一的"独占锁"，任何 SD 访问前先上锁，用完解锁。
 *          烧录期间由 App 层调用 DRV_SDCARD_Lock() 独占，USB MSC 回调会拿到忙状态。
 * ========================================================================== */
#ifndef __DRV_SDCARD_H
#define __DRV_SDCARD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* SD 卡操作结果 */
typedef enum
{
    DRV_SD_OK       = 0U,   /* 成功 */
    DRV_SD_BUSY     = 1U,   /* 卡被其他上下文占用 */
    DRV_SD_ERROR    = 2U,   /* 读写错误 */
    DRV_SD_TIMEOUT  = 3U,   /* 等待超时 */
    DRV_SD_NOCARD   = 4U    /* 未检测到卡 */
} drv_sd_status_t;

/**
 * @brief  初始化 SD 卡驱动（不重复初始化 hsd，只做本层状态准备）
 */
void drv_sdcard_init(void);

/**
 * @brief  申请 SD 卡独占访问权
 * @retval 1=拿到锁，0=已被占用
 */
uint8_t drv_sdcard_lock(void);

/**
 * @brief  释放 SD 卡独占访问权
 */
void drv_sdcard_unlock(void);

/**
 * @brief  查询当前是否被占用（供 USB MSC 回调判断）
 */
uint8_t drv_sdcard_is_locked(void);

/**
 * @brief  检测卡是否在位
 */
uint8_t drv_sdcard_is_present(void);

/**
 * @brief  读块（带超时，替代原死循环 while）
 */
drv_sd_status_t drv_sdcard_read_blocks(uint8_t *buf, uint32_t blk_addr, uint16_t blk_len, uint32_t timeout_ms);

/**
 * @brief  写块（带超时）
 */
drv_sd_status_t drv_sdcard_write_blocks(const uint8_t *buf, uint32_t blk_addr, uint16_t blk_len, uint32_t timeout_ms);

/**
 * @brief  获取容量信息
 * @param  p_block_num: 输出块数
 * @param  p_block_size: 输出块大小
 */
drv_sd_status_t drv_sdcard_get_capacity(uint32_t *p_block_num, uint16_t *p_block_size);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_SDCARD_H */
