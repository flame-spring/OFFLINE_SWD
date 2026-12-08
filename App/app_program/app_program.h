/* ============================================================================
 * @file    app_program.h
 * @brief   App 层 - 烧录流程状态机接口
 * @note    短按按键触发；状态机分步推进，每步都很短，不阻塞调度器。
 *          流程：IDLE -> 读固件 -> 连目标 -> 擦写校验 -> 报结果。
 * ========================================================================== */
#ifndef __APP_PROGRAM_H
#define __APP_PROGRAM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * @brief  烧录任务初始化
 */
void app_program_init(void);

/**
 * @brief  烧录状态机 tick（调度器周期调用）
 */
void app_program_task(void);

/**
 * @brief  注入按键事件（由按键扫描任务转发）
 * @param  evt_short: 1=短按（启动烧录）
 */
void app_program_on_key(uint8_t evt_short);

#ifdef __cplusplus
}
#endif

#endif /* __APP_PROGRAM_H */
