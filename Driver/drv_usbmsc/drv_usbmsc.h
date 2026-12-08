/* ============================================================================
 * @file    drv_usbmsc.h
 * @brief   Driver 层 - USB MSC 大容量存储桥接接口
 * @note    实现 STORAGE_* 回调的实际逻辑；CubeMX 生成的 usbd_storage_if.c
 *          只保留一层薄壳转调本文件，便于分层管理和后续维护。
 * ========================================================================== */
#ifndef __DRV_USBMSC_H
#define __DRV_USBMSC_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* MSC SCSI expects Read/Write failures to be negative. */
#define DRV_MSC_OK   (0)
#define DRV_MSC_FAIL (-1)

typedef struct
{
    uint32_t capacity_calls;
    uint32_t capacity_failures;
    uint32_t read_calls;
    uint32_t read_failures;
    uint32_t lba0_reads;
    uint16_t lba0_signature;
    uint32_t last_read_lba;
    uint32_t last_sd_error;
    uint8_t last_read_status;
} drv_msc_diag_t;

int8_t drv_msc_init(void);
int8_t drv_msc_get_capacity(uint32_t *block_num, uint16_t *block_size);
int8_t drv_msc_is_ready(void);
int8_t drv_msc_is_write_protected(void);
int8_t drv_msc_read(uint8_t *buf, uint32_t blk_addr, uint16_t blk_len);
int8_t drv_msc_write(uint8_t *buf, uint32_t blk_addr, uint16_t blk_len);
void drv_msc_get_diag(drv_msc_diag_t *diag);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_USBMSC_H */
