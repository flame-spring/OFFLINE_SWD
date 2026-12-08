/* ============================================================================
 * @file    bsp_board.c
 * @brief   BSP 层 - 板级资源初始化实现
 * @note    初始化 GPIO/DMA、SDIO、串口和 FatFs 驱动。
 *          USB 在 App 完成首次挂载后启动，避免枚举与 SD 初始化并发。
 * ========================================================================== */
#include "bsp_board.h"
#include "gpio.h"
#include "dma.h"
#include "sdio.h"
#include "usart.h"
#include "fatfs.h"

/*
 * 注意职责边界：HAL_Init() 与 SystemClock_Config() 由 main.c 保留（CubeMX 管理时钟），
 * 本层只负责外设初始化，绝不重复调用那两个函数——重复配置时钟会导致系统异常。
 */
void bsp_board_init(void)
{
    MX_GPIO_Init();
    MX_DMA_Init();
    MX_SDIO_SD_Init();
    MX_USART1_UART_Init();      /* Ymodem 备用通道 */
    MX_USART6_UART_Init();      /* DEBUG 口 PC6/PC7 */
    MX_FATFS_Init();            /* Link SD 驱动，真正 mount 由 App 层做 */
}
