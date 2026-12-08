/* ============================================================================
 * @file    hal_delay.h
 * @brief   HAL 层 - 精确延时接口
 * @note    基于 Cortex-M4 的 DWT 周期计数器实现，不占用任何定时器，
 *          也不依赖 SysTick/HAL 时基，避免 SDIO/USB 中断打断 SWD 时序。
 * ========================================================================== */
#ifndef __HAL_DELAY_H
#define __HAL_DELAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"   /* 仅依赖芯片 HAL 头文件，符合最底层约束 */

/**
 * @brief  初始化 DWT 周期计数器（在进入 SWD 时序前调用一次）
 * @note    F407 主频 168MHz，一个周期约 5.95ns
 */
void HAL_Delay_Init(void);

/**
 * @brief  微秒级忙等延时（基于 DWT->CYCCNT，精度约 1 个 CPU 周期）
 * @param  us: 需要延时的微秒数
 */
void HAL_Delay_us(uint32_t us);

/**
 * @brief  毫秒级忙等延时
 * @param  ms: 需要延时的毫秒数
 */
void HAL_Delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* __HAL_DELAY_H */
