/* ============================================================================
 * @file    drv_debug.h
 * @brief   Driver 层 - DEBUG 串口（USART6, PC6/PC7）接口
 * @note    printf 重定向到 USART6；USART1 保留给 Ymodem 备用通道。
 * ========================================================================== */
#ifndef __DRV_DEBUG_H
#define __DRV_DEBUG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * @brief  DEBUG 串口初始化（句柄由 MX_USART6_UART_Init 配好，这里启用接收中断）
 */
void drv_debug_init(void);

/**
 * @brief  发送单字节（轮询，可用于中断上下文）
 */
void drv_debug_putc(uint8_t ch);

/**
 * @brief  发送字符串
 */
void drv_debug_puts(const char *str);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_DEBUG_H */
