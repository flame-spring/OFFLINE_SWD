/* ============================================================================
 * @file    bsp_led.h
 * @brief   BSP 层 - 板载单色 LED（PB2，高电平点亮）灯语接口
 * @note    只有一颗绿灯，用闪烁"频率编码"表达状态，具体灯语由 App 层策略决定，
 *          本层只提供"设置闪烁模式 + 周期刷新"的通用能力。
 * ========================================================================== */
#ifndef __BSP_LED_H
#define __BSP_LED_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* LED 闪烁模式（周期单位 ms；ON/OFF 各自持续时间） */
typedef enum
{
    BSP_LED_OFF       = 0U,   /* 常灭：待机 */
    BSP_LED_ON        = 1U,   /* 常亮：完成 */
    BSP_LED_SLOW      = 2U,   /* 慢闪 800ms：就绪 */
    BSP_LED_FAST      = 3U,   /* 快闪 150ms：烧录中 */
    BSP_LED_BURST     = 4U    /* 急闪 60ms：错误 */
} bsp_led_mode_t;

/**
 * @brief  LED 初始化
 */
void bsp_led_init(void);

/**
 * @brief  设置闪烁模式
 */
void bsp_led_set_mode(bsp_led_mode_t mode);

/**
 * @brief  周期刷新（由调度器按 1ms 节拍调用，非阻塞）
 */
void bsp_led_refresh(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LED_H */
