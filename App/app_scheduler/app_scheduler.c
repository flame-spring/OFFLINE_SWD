/* ============================================================================
 * @file    app_scheduler.c
 * @brief   App 层 - 裸机协作式任务调度器实现
 * @note    设计要点：
 *          1) 协作式：任务自己执行完才返回，调度器不会在中途切换，天然保护 SWD 时序；
 *          2) 无阻塞：所有任务必须短小，长流程（烧录）拆成状态机分多次执行；
 *          3) tick 用 HAL_GetTick()，无符号减法处理溢出回绕。
 * ========================================================================== */
#include "app_scheduler.h"
#include "stm32f4xx_hal.h"

static app_task_t s_tasks[APP_SCHED_MAX_TASKS];
static uint8_t s_task_count = 0U;

void app_sched_init(void)
{
    uint32_t i;
    for (i = 0U; i < APP_SCHED_MAX_TASKS; i++)
    {
        s_tasks[i].fn = (app_task_fn)0;
        s_tasks[i].period_ms = 0U;
        s_tasks[i].last_ms = 0U;
        s_tasks[i].enabled = 0U;
    }
    s_task_count = 0U;
}

uint8_t app_sched_register(app_task_fn fn, uint32_t period_ms)
{
    uint8_t idx;

    if ((fn == (app_task_fn)0) || (period_ms == 0U))
    {
        return 0xFFU;   /* 非法参数 */
    }
    if (s_task_count >= APP_SCHED_MAX_TASKS)
    {
        return 0xFFU;   /* 任务槽满 */
    }

    idx = s_task_count++;
    s_tasks[idx].fn = fn;
    s_tasks[idx].period_ms = period_ms;
    s_tasks[idx].last_ms = HAL_GetTick();
    s_tasks[idx].enabled = 1U;
    return idx;
}

void app_sched_enable(uint8_t index, uint8_t enable)
{
    if (index < APP_SCHED_MAX_TASKS)
    {
        s_tasks[index].enabled = (enable != 0U) ? 1U : 0U;
    }
}

void app_sched_run(void)
{
    uint32_t now;
    uint32_t i;

    for (;;)
    {
        now = HAL_GetTick();

        /* 轮询所有任务，到期的执行 */
        for (i = 0U; i < s_task_count; i++)
        {
            if (s_tasks[i].enabled == 0U)
            {
                continue;
            }
            /* 无符号减法天然处理 tick 溢出 */
            if ((now - s_tasks[i].last_ms) >= s_tasks[i].period_ms)
            {
                s_tasks[i].last_ms = now;
                s_tasks[i].fn();      /* 协作执行，跑完才返回 */
            }
        }
    }
}
