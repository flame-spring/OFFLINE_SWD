/* ============================================================================
 * @file    bsp_led.c
 * @brief   BSP 层 - 板载单色 LED 实现
 * @note    用"累计节拍 + 模式周期"实现非阻塞闪烁，不占用任何延时，
 *          由调度器每个 tick 调一次 refresh，绝不阻塞 SWD 时序。
 * ========================================================================== */
#include "bsp_led.h"
#include "main.h"       /* LED_Pin / LED_GPIO_Port */

/* 各模式的高/低电平持续时间（ms） */
static const uint16_t s_on_ms[]  = { 0U, 0U, 400U, 75U, 30U };
static const uint16_t s_off_ms[] = { 0U, 0U, 400U, 75U, 30U };

static bsp_led_mode_t s_mode = BSP_LED_OFF;
static uint16_t s_tick = 0U;      /* 当前模式内的节拍计数 */
static uint8_t  s_state = 0U;     /* 当前输出电平：0=灭，1=亮 */

/* 底层写灯：高电平点亮 */
static void led_write(uint8_t on)
{
    if (on)
    {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
    }
    else
    {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
    }
}

void bsp_led_init(void)
{
    s_mode = BSP_LED_OFF;
    s_tick = 0U;
    s_state = 0U;
    led_write(0U);
}

void bsp_led_set_mode(bsp_led_mode_t mode)
{
    s_mode = mode;
    s_tick = 0U;

    /* 常亮/常灭立即生效，闪烁模式从"亮"开始 */
    if (mode == BSP_LED_ON)
    {
        s_state = 1U;
        led_write(1U);
    }
    else if (mode == BSP_LED_OFF)
    {
        s_state = 0U;
        led_write(0U);
    }
    else
    {
        s_state = 1U;
        led_write(1U);
    }
}

void bsp_led_refresh(void)
{
    uint16_t period;
    uint16_t on_time;

    /* 常亮/常灭无需刷新 */
    if ((s_mode == BSP_LED_ON) || (s_mode == BSP_LED_OFF))
    {
        return;
    }

    on_time = s_on_ms[(uint8_t)s_mode];
    period  = (uint16_t)(on_time + s_off_ms[(uint8_t)s_mode]);

    s_tick++;
    if (s_tick >= period)
    {
        s_tick = 0U;
    }

    if (s_tick < on_time)
    {
        if (s_state == 0U)
        {
            s_state = 1U;
            led_write(1U);
        }
    }
    else
    {
        if (s_state != 0U)
        {
            s_state = 0U;
            led_write(0U);
        }
    }
}
