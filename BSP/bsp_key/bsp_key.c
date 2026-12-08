/* ============================================================================
 * @file    bsp_key.c
 * @brief   BSP 层 - 用户按键实现
 * @note    PA0 外置下拉，按下为高电平——读 GPIO_PIN_SET 才算按下，
 *          与天空星硬件一致（曾在这里踩过坑，写成下降沿会完全没反应）。
 * ========================================================================== */
#include "bsp_key.h"
#include "main.h"       /* KEY_Pin / KEY_GPIO_Port */

/* 内部状态机 */
static uint8_t  s_debounce_cnt = 0U;   /* 消抖计数 */
static uint8_t  s_pressed = 0U;        /* 稳定按下状态 */
static uint16_t s_hold_ms = 0U;        /* 按住时长（按扫描周期累加） */
static uint8_t  s_long_fired = 0U;     /* 长按事件已发过标志，避免重复触发 */

/* 读原始电平：PA0 高 = 按下 */
static uint8_t key_level(void)
{
    return (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_SET) ? 1U : 0U;
}

void bsp_key_init(void)
{
    s_debounce_cnt = 0U;
    s_pressed = 0U;
    s_hold_ms = 0U;
    s_long_fired = 0U;
}

bsp_key_event_t bsp_key_scan(void)
{
    bsp_key_event_t evt = BSP_KEY_NONE;
    uint8_t level = key_level();
    uint8_t scan_ms = 10U;   /* 本函数约定由调度器每 10ms 调用 */

    /* 消抖：连续多次读到同一电平才确认 */
    if (level != s_pressed)
    {
        s_debounce_cnt++;
        if (s_debounce_cnt >= BSP_KEY_DEBOUNCE)
        {
            s_debounce_cnt = 0U;
            if (level == 1U)
            {
                /* 确认按下 */
                s_pressed = 1U;
                s_hold_ms = 0U;
                s_long_fired = 0U;
            }
            else
            {
                /* 确认松开：若没触发过长按，则算短按 */
                if ((s_long_fired == 0U) && (s_hold_ms < BSP_KEY_LONG_MS))
                {
                    evt = BSP_KEY_SHORT;
                }
                s_pressed = 0U;
            }
        }
    }
    else
    {
        s_debounce_cnt = 0U;
    }

    /* 按住期间累计时长，达到门槛发一次长按事件 */
    if ((s_pressed == 1U) && (s_long_fired == 0U))
    {
        s_hold_ms = (uint16_t)(s_hold_ms + scan_ms);
        if (s_hold_ms >= BSP_KEY_LONG_MS)
        {
            s_long_fired = 1U;
            evt = BSP_KEY_LONG;
        }
    }

    return evt;
}
