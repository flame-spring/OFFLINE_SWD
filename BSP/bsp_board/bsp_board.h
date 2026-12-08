/* ============================================================================
 * @file    bsp_board.h
 * @brief   BSP 层 - 板级资源初始化汇总接口
 * @note    把 CubeMX 生成的 MX_* 初始化集中在一处调用，main.c 只调一个函数。
 * ========================================================================== */
#ifndef __BSP_BOARD_H
#define __BSP_BOARD_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  板级初始化：GPIO、DMA、SDIO、USART1/6 和 FatFs 驱动
 */
void bsp_board_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_BOARD_H */
