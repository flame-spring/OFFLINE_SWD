/* ============================================================================
 * @file    drv_debug.c
 * @brief   Driver 层 - DEBUG 串口实现 + printf 重定向
 * @note    底层寄存器直接发，不走 HAL 锁，避免在中断上下文被 HAL 锁卡住。
 *          syscalls.c 里的 __io_putchar 是 weak 符号，这里给出强实现覆盖它。
 * ========================================================================== */
#include "drv_debug.h"
#include "usart.h"      /* huart6 */
#include "stdio.h"

/* USART_SR_TXE 直接使用芯片头文件 stm32f407xx.h 中的定义，无需重复定义 */

void drv_debug_init(void)
{
    /*
     * DEBUG 口当前只用于 printf 输出，不开 RXNE 接收中断——
     * 开着会让总线空闲时反复进中断，白白打断 SWD 时序。
     * 将来要做调试命令接收时，再在这里开启并补 HAL_UART_RxCpltCallback。
     */
    (void)&huart6;   /* 句柄由 MX_USART6_UART_Init 配好，发送走寄存器，这里仅需引用避免告警 */
}

void drv_debug_putc(uint8_t ch)
{
    /* 等发送寄存器空：加超时保护，防止串口没接时死等 */
    uint32_t tick = HAL_GetTick();
    while ((USART6->SR & USART_SR_TXE) == 0U)
    {
        if ((HAL_GetTick() - tick) > 100U)
        {
            break;   /* 100ms 发不出去就放弃，绝不卡死主循环 */
        }
    }
    USART6->DR = (uint32_t)(ch & 0xFFU);
}

void drv_debug_puts(const char *str)
{
    while (*str != '\0')
    {
        drv_debug_putc((uint8_t)*str++);
    }
}

/* printf 重定向入口：syscalls.c 的 _write 会调用本函数 */
int __io_putchar(int ch)
{
    drv_debug_putc((uint8_t)ch);
    return ch;
}
