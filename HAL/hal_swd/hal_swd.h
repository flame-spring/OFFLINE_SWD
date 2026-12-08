/* ============================================================================
 * @file    hal_swd.h
 * @brief   HAL 层 - SWD 物理层（GPIO 位翻转 + 临界区）
 * @note    这一层只做最底层的电平/方向操作，不含任何 SWD 协议语义。
 *          SWCLK = PB13（推挽输出），SWDIO = PB14（双向，输出推挽/输入上拉）。
 *          与技术方案引脚表保持一致；PB14 方向靠 MODER 寄存器直接切换。
 * ========================================================================== */
#ifndef __HAL_SWD_H
#define __HAL_SWD_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* ---------------- 引脚定义（与实际硬件一致，HAL 层自包含，不依赖 main.h） ---------------- */
#define HAL_SWD_CLK_PORT        GPIOB
#define HAL_SWD_CLK_PIN         GPIO_PIN_13     /* T_SWSLK */
#define HAL_SWD_IO_PORT         GPIOB
#define HAL_SWD_IO_PIN          GPIO_PIN_14     /* T_SWDIO */

/* ---------------- 临界区：SWD 一帧收发期间必须关中断 ---------------- */
/* 关全局中断，返回是否原本开中断，便于嵌套恢复 */
uint32_t HAL_SWD_EnterCritical(void);
/* 恢复中断状态（参数是 EnterCritical 的返回值） */
void     HAL_SWD_ExitCritical(uint32_t primask);

/* ---------------- 物理层初始化 ---------------- */
void HAL_SWD_PhysInit(void);
void HAL_SWD_SetClockHz(uint32_t clock_hz);

/* ---------------- SWCLK 操作 ---------------- */
void HAL_SWD_ClkLow(void);      /* SWCLK 拉低 */
void HAL_SWD_ClkHigh(void);     /* SWCLK 拉高 */
void HAL_SWD_ClkPulse(void);    /* One cycle: low then high, idle high */
uint8_t HAL_SWD_ClkReadBit(void);
uint8_t HAL_SWD_ClkWriteReadBit(uint8_t bit);

/* ---------------- SWDIO 操作 ---------------- */
void     HAL_SWD_IoOutput(void);        /* SWDIO 切换为推挽输出（主机驱动） */
void     HAL_SWD_IoInput(void);         /* SWDIO 切换为上拉输入（主机释放，读从机） */
void     HAL_SWD_IoWriteBit(uint8_t bit);/* 输出 1 个bit（0/1） */
uint8_t  HAL_SWD_IoReadBit(void);       /* 读取 1 个bit */
void     HAL_SWD_IoSetHigh(void);       /* SWDIO 输出高（用于 Line Reset） */

#ifdef __cplusplus
}
#endif

#endif /* __HAL_SWD_H */
