/* ============================================================================
 * @file    drv_flash_algo.h
 * @brief   Driver 层 - 目标芯片 Flash 算法执行器接口
 * @note    通过 MEM-AP 操作 STM32F103 Flash 控制器并读回校验。
 * ========================================================================== */
#ifndef __DRV_FLASH_ALGO_H
#define __DRV_FLASH_ALGO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "drv_swd_protocol.h"

/* Supported target geometry. */
typedef struct
{
    const char *name;           /* 目标型号名，如 "STM32F103C8" */
    uint32_t    idcode_mask;    /* 用于匹配的 IDCODE 掩码 */
    uint32_t    idcode_value;   /* 匹配值 */
    uint32_t    flash_base;     /* 目标 Flash 起始地址 */
    uint32_t    flash_size;     /* 目标 Flash 大小（字节） */
    uint32_t    page_size;      /* 页大小（字节） */
} drv_flash_algo_t;

/**
 * @brief  按 IDCODE 查找匹配的算法描述
 * @param  idcode: 目标芯片读到的 IDCODE
 * @retval 匹配的描述指针，未找到返回 0
 */
const drv_flash_algo_t *drv_flash_find_algo(uint32_t idcode);

/**
 * @brief  逐页擦除、半字写入、读回校验
 * @param  algo: 算法描述
 * @param  image: 固件镜像首地址
 * @param  image_size: 固件大小（字节）
 * @note   仅擦除固件覆盖的页。
 */
drv_swd_status_t drv_flash_program(const drv_flash_algo_t *algo,
                                   const uint8_t *image, uint32_t image_size);
uint8_t drv_flash_last_stage(void);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_FLASH_ALGO_H */
