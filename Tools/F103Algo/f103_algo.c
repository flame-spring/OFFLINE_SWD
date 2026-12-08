/* ============================================================================
 * STM32F103C8T6 Flash 编程算法（CMSIS-Pack 约定）
 * 用 arm-none-eabi-gcc -mthumb -mcpu=cortex-m3 编译后提取机器码 blob
 * 参数：R0=arg1, R1=arg2, R2=arg3, R3=status指针（由 drv_flash_run 传入）
 * 状态码写入 R3 指向的内存，函数返回后 LR 指向 BKPT 触发 halt
 * ========================================================================== */
#include <stdint.h>

#define FLASH_BASE  0x40022000UL
#define FLASH_KEYR  (*(volatile uint32_t *)(FLASH_BASE + 0x04UL))
#define FLASH_SR    (*(volatile uint32_t *)(FLASH_BASE + 0x0CUL))
#define FLASH_CR    (*(volatile uint32_t *)(FLASH_BASE + 0x10UL))
#define FLASH_AR    (*(volatile uint32_t *)(FLASH_BASE + 0x14UL))

#define FKEY1       0x45670123UL
#define FKEY2       0xCDEF89ABUL
#define CR_PG       (1UL << 0)
#define CR_PER      (1UL << 1)
#define CR_START    (1UL << 6)
#define CR_LOCK     (1UL << 7)
#define SR_BUSY     (1UL << 0)

static void flash_unlock(void)
{
    FLASH_KEYR = FKEY1;
    FLASH_KEYR = FKEY2;
}

static void flash_lock(void)
{
    FLASH_CR |= CR_LOCK;
}

static void flash_wait_busy(void)
{
    while ((FLASH_SR & SR_BUSY) != 0UL) { }
}

/* Init: 解锁 + 等待空闲。arg1=flash基址, arg2=频率, arg3=功能码 */
void algo_init(uint32_t a1, uint32_t a2, uint32_t a3, volatile uint32_t *status)
{
    (void)a1; (void)a2; (void)a3;
    flash_unlock();
    flash_wait_busy();
    *status = 0UL;
}

/* EraseSector: arg1=扇区(页)起始地址 */
void algo_erase(uint32_t addr, uint32_t a2, uint32_t a3, volatile uint32_t *status)
{
    (void)a2; (void)a3;
    flash_unlock();
    flash_wait_busy();
    FLASH_CR |= CR_PER;
    FLASH_AR = addr;
    FLASH_CR |= CR_START;
    flash_wait_busy();
    FLASH_CR &= ~CR_PER;
    flash_lock();
    *status = 0UL;
}

/* ProgramBlock: arg1=目标Flash地址, arg2=源RAM地址, arg3=字节数 */
void algo_program(uint32_t addr, const uint8_t *src, uint32_t size, volatile uint32_t *status)
{
    uint32_t i;
    uint32_t words = size / 2UL;

    flash_unlock();
    flash_wait_busy();
    FLASH_CR |= CR_PG;
    for (i = 0UL; i < words; i++)
    {
        uint32_t offset = i * 2UL;
        uint16_t halfword = (uint16_t)((uint16_t)src[offset] |
                                       ((uint16_t)src[offset + 1UL] << 8));
        *(volatile uint16_t *)(addr + offset) = halfword;
        flash_wait_busy();
    }
    FLASH_CR &= ~CR_PG;
    flash_lock();
    *status = 0UL;
}

/* Verify: arg1=Flash地址, arg2=源地址, arg3=字节数；不等则 status=1 */
void algo_verify(uint32_t addr, const uint8_t *src, uint32_t size, volatile uint32_t *status)
{
    uint32_t i;
    uint32_t bad = 0UL;

    for (i = 0UL; i < size; i++)
    {
        if (*(volatile uint8_t *)(addr + i) != src[i])
        {
            bad = 1UL;
            break;
        }
    }
    *status = bad;
}
