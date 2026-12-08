/* ============================================================================
 * @file    hal_delay.c
 * @brief   HAL 层 - 精确延时实现
 * @note    SWD bit-bang 对时钟边沿间隔敏感，SysTick/ TIM7 中断会插进时序，
 *          故这里直接用 DWT->CYCCNT 数 CPU 周期做忙等，全程关中断由调用方保证。
 * ========================================================================== */
#include "hal_delay.h"

/* 系统主频：F407 配置为 168MHz，供周期换算使用 */
#define HAL_SYSCLK_HZ   (168000000UL)

static uint32_t s_cycles_per_us = 168UL;   /* 每微秒对应的 CPU 周期数，初始化时计算 */

void HAL_Delay_Init(void)
{
    /* 使能 DWT 及其周期计数器：DEMCR.TRCENA 置 1 后才能写 CYCCNT */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* 按实际系统时钟算出每微秒周期数，避免主频改动后延时失准 */
    s_cycles_per_us = HAL_SYSCLK_HZ / 1000000UL;
}

void HAL_Delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * s_cycles_per_us;

    /* CYCCNT 为 32 位自由计数器，直接用无符号减法天然处理溢出回绕 */
    while ((DWT->CYCCNT - start) < ticks)
    {
        /* 忙等，不释放 CPU */
    }
}

void HAL_Delay_ms(uint32_t ms)
{
    /* 拆成 1ms 一段，避免 us 值过大造成乘法溢出 */
    while (ms--)
    {
        HAL_Delay_us(1000UL);
    }
}
