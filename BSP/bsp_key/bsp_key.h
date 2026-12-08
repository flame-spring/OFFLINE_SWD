/* ============================================================================
 * @file    bsp_key.h
 * @brief   BSP 层 - 用户按键（PA0，外置下拉，按下为高电平）接口
 * @note    软件消抖 + 短按/长按事件识别，非阻塞，由调度器周期扫描。
 * ========================================================================== */
#ifndef __BSP_KEY_H
#define __BSP_KEY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 按键事件 */
typedef enum
{
    BSP_KEY_NONE      = 0U,   /* 无事件 */
    BSP_KEY_SHORT     = 1U,   /* 短按（启动烧录） */
    BSP_KEY_LONG      = 2U    /* 长按（进入在线 DAP 模式，预留） */
} bsp_key_event_t;

/* 长按判定门槛（ms） */
#define BSP_KEY_LONG_MS  (1500U)
/* 消抖确认节拍数（扫描周期 10ms，约 30ms 消抖） */
#define BSP_KEY_DEBOUNCE (3U)

/**
 * @brief  按键初始化
 */
void bsp_key_init(void);

/**
 * @brief  周期扫描（调度器每 10ms 调一次），返回本次产生的事件
 */
bsp_key_event_t bsp_key_scan(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_KEY_H */
