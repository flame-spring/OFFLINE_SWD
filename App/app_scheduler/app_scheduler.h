/* ============================================================================
 * @file    app_scheduler.h
 * @brief   App 层 - 裸机协作式任务调度器接口
 * @note    非抢占式时间片轮询：每个任务有独立周期，到期就执行，执行完立即返回。
 *          没有上下文切换、没有栈开销，SWD bit-bang 全程不会被调度器抢占。
 *          时基来自 HAL_GetTick()（TIM7，1ms），RTOS 已移除。
 * ========================================================================== */
#ifndef __APP_SCHEDULER_H
#define __APP_SCHEDULER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 任务回调原型 */
typedef void (*app_task_fn)(void);

/* 任务槽位定义 */
typedef struct
{
    app_task_fn fn;        /* 任务函数 */
    uint32_t    period_ms; /* 执行周期（ms），0 表示未启用 */
    uint32_t    last_ms;   /* 上次执行时刻（tick） */
    uint8_t     enabled;   /* 使能标志 */
} app_task_t;

#define APP_SCHED_MAX_TASKS (8U)   /* 最大任务数 */

/**
 * @brief  调度器初始化
 */
void app_sched_init(void);

/**
 * @brief  注册一个周期任务
 * @param  fn: 任务函数
 * @param  period_ms: 周期（ms）
 * @retval 任务索引（0~MAX-1），失败返回 0xFF
 */
uint8_t app_sched_register(app_task_fn fn, uint32_t period_ms);

/**
 * @brief  使能/禁用某任务
 */
void app_sched_enable(uint8_t index, uint8_t enable);

/**
 * @brief  调度器主循环：无限轮询，依次调度到期任务
 * @note    本函数不返回。空闲时短暂 __WFI 降功耗（可由中断唤醒）。
 */
void app_sched_run(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_SCHEDULER_H */
