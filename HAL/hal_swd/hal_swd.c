/* ============================================================================
 * @file    hal_swd.c
 * @brief   HAL 层 - SWD 物理层实现
 * @note    全部用 BSRR / MODER / IDR 寄存器直接操作，不走 HAL_GPIO_WritePin，
 *          因为 HAL 库函数带参数检查和锁，会拉长时钟边沿、劣化时序。
 *          Output cycles end with SWCLK high; input is sampled while low.
 * ========================================================================== */
#include "hal_swd.h"
#include "hal_delay.h"

/* PB14 在 MODER 寄存器中的位偏移：每个 GPIO 引脚占 2bit，14号脚 = 28:29 位 */
#define HAL_SWD_IO_MODER_SHIFT   (14U * 2U)
#define HAL_SWD_IO_MODER_MASK    (0x3UL << HAL_SWD_IO_MODER_SHIFT)
#define HAL_SWD_IO_MODER_OUTPUT  (0x1UL << HAL_SWD_IO_MODER_SHIFT)   /* 01 = 通用输出 */
#define HAL_SWD_IO_MODER_INPUT   (0x0UL << HAL_SWD_IO_MODER_SHIFT)   /* 00 = 输入 */

/* PB14 在 PUPDR 寄存器中的位偏移：14号脚 = 28:29 位 */
#define HAL_SWD_IO_PUPDR_SHIFT   (14U * 2U)
#define HAL_SWD_IO_PUPDR_MASK    (0x3UL << HAL_SWD_IO_PUPDR_SHIFT)
#define HAL_SWD_IO_PUPDR_PULLUP  (0x1UL << HAL_SWD_IO_PUPDR_SHIFT)   /* 01 = 上拉 */

#define HAL_SWD_CONNECT_CLOCK_HZ (100000UL)
#define HAL_SWD_MAX_CLOCK_HZ     (10000000UL)
static uint32_t s_half_cycles;

static void swd_half_period(void)
{
    uint32_t start = DWT->CYCCNT;

    while ((DWT->CYCCNT - start) < s_half_cycles)
    {
    }
}

void HAL_SWD_SetClockHz(uint32_t clock_hz)
{
    if ((clock_hz == 0U) || (clock_hz > HAL_SWD_MAX_CLOCK_HZ))
    {
        clock_hz = HAL_SWD_CONNECT_CLOCK_HZ;
    }
    s_half_cycles = SystemCoreClock / (2UL * clock_hz);
}

/* -------------------------------------------------------------------------- */
uint32_t HAL_SWD_EnterCritical(void)
{
    /* __get_PRIMASK 读回中断屏蔽状态；__disable_irq 关全局中断（除 NMI/HardFault） */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

void HAL_SWD_ExitCritical(uint32_t primask)
{
    /* 只恢复原先开中断的状态，避免把本就关闭的中断意外打开 */
    if (primask == 0U)
    {
        __enable_irq();
    }
}

void HAL_SWD_PhysInit(void)
{
    GPIO_InitTypeDef gpio = {0};

    HAL_SWD_SetClockHz(HAL_SWD_CONNECT_CLOCK_HZ);
    /* 时钟已在 MX_GPIO_Init 打开，这里重复开启保证 HAL 层独立可用 */
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* SWCLK idles high, matching the CMSIS-DAP SW_DP.c cycle macros. */
    gpio.Pin   = HAL_SWD_CLK_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(HAL_SWD_CLK_PORT, &gpio);
    HAL_GPIO_WritePin(HAL_SWD_CLK_PORT, HAL_SWD_CLK_PIN, GPIO_PIN_SET);

    /* SWDIO：先按推挽输出配置，方向切换在收发时由 MODER 直接改 */
    gpio.Pin   = HAL_SWD_IO_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(HAL_SWD_IO_PORT, &gpio);
    HAL_GPIO_WritePin(HAL_SWD_IO_PORT, HAL_SWD_IO_PIN, GPIO_PIN_SET);
}

/* -------------------------------------------------------------------------- */
void HAL_SWD_ClkLow(void)
{
    /* BSRR 高 16 位写 1 = 复位（拉低），原子操作，无读改写竞争 */
    HAL_SWD_CLK_PORT->BSRR = (uint32_t)HAL_SWD_CLK_PIN << 16U;
}

void HAL_SWD_ClkHigh(void)
{
    /* BSRR 低 16 位写 1 = 置位（拉高） */
    HAL_SWD_CLK_PORT->BSRR = HAL_SWD_CLK_PIN;
}

void HAL_SWD_ClkPulse(void)
{
    HAL_SWD_ClkLow();
    swd_half_period();
    HAL_SWD_ClkHigh();
    swd_half_period();
}

uint8_t HAL_SWD_ClkReadBit(void)
{
    uint8_t bit;

    HAL_SWD_ClkLow();
    swd_half_period();
    bit = HAL_SWD_IoReadBit();
    HAL_SWD_ClkHigh();
    swd_half_period();
    return bit;
}

uint8_t HAL_SWD_ClkWriteReadBit(uint8_t bit)
{
    HAL_SWD_IoWriteBit(bit);
    return HAL_SWD_ClkReadBit();
}

/* -------------------------------------------------------------------------- */
void HAL_SWD_IoOutput(void)
{
    /* 直接改 MODER：先清位再写输出模式（01），避免影响同端口其他引脚 */
    HAL_SWD_IO_PORT->MODER = (HAL_SWD_IO_PORT->MODER & ~HAL_SWD_IO_MODER_MASK) | HAL_SWD_IO_MODER_OUTPUT;
}

void HAL_SWD_IoInput(void)
{
    /* 切输入（00）并打开内部上拉，与硬件 10k 上拉叠加，保证总线空闲为高 */
    HAL_SWD_IO_PORT->MODER = (HAL_SWD_IO_PORT->MODER & ~HAL_SWD_IO_MODER_MASK) | HAL_SWD_IO_MODER_INPUT;
    HAL_SWD_IO_PORT->PUPDR = (HAL_SWD_IO_PORT->PUPDR & ~HAL_SWD_IO_PUPDR_MASK) | HAL_SWD_IO_PUPDR_PULLUP;
}

void HAL_SWD_IoWriteBit(uint8_t bit)
{
    if (bit)
    {
        HAL_SWD_IO_PORT->BSRR = HAL_SWD_IO_PIN;
    }
    else
    {
        HAL_SWD_IO_PORT->BSRR = (uint32_t)HAL_SWD_IO_PIN << 16U;
    }
}

uint8_t HAL_SWD_IoReadBit(void)
{
    /* 读 IDR 对应位，返回规范化 0/1 */
    return (HAL_SWD_IO_PORT->IDR & HAL_SWD_IO_PIN) ? 1U : 0U;
}

void HAL_SWD_IoSetHigh(void)
{
    HAL_SWD_IO_PORT->BSRR = HAL_SWD_IO_PIN;
}
