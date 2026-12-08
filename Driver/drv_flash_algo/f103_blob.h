/* ============================================================================
 * @file    f103_blob.h
 * @brief   STM32F103C8T6 的 Flash 算法机器码（Thumb 指令）
 * @note    来源：手写 CMSIS-Pack 约定算法 C 源码，用 arm-none-eabi-gcc
 *          -mthumb -mcpu=cortex-m3 -Os 编译，链接到 0x20000000 后提取 .text。
 *          算法源码与生成脚本见工程 Tools/F103Algo/ 目录，可重新生成验证。
 *
 *          数组布局（字偏移，相对 ram_base）：
 *            0  : BKPT 指令 —— drv_flash_run 把 LR 设为 ram_base，算法返回
 *                 时执行此 BKPT 使内核 halt，主机才能读回状态字
 *            5  : algo_init     入口（解锁 + 等空闲）
 *            14 : algo_erase    入口（页擦除，arg1=页地址）
 *            32 : algo_program  入口（半字编程，arg1=目标地址 arg2=源 arg3=字节数）
 *            57 : algo_verify   入口（逐字节比对，arg1=Flash arg2=源 arg3=字节数）
 *          共 65 字（260 字节），装载到目标 SRAM 0x20000000。
 * ========================================================================== */
#ifndef __F103_BLOB_H
#define __F103_BLOB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 算法函数入口偏移（单位：32bit 字） */
#define F103_BLOB_INIT_OFF   (5UL)
#define F103_BLOB_ERASE_OFF  (14UL)
#define F103_BLOB_WRITE_OFF  (32UL)
#define F103_BLOB_VERIFY_OFF (57UL)
#define F103_BLOB_WORDS      (65UL)

/* 注意：状态字由算法写入 R3 指向的地址，即 param_base + 0 */
#define F103_BLOB_STATUS_OFF (0UL)

static const uint32_t f103_blob[] =
{
    0xBE00BE00UL, 0x68D34A02UL, 0xD4FC07DBUL, 0xBF004770UL, 0x40022000UL, 0x4619B508UL,
    0x4B064A05UL, 0xF102605AUL, 0x605A3288UL, 0xFFEEF7FFUL, 0x600B2300UL, 0xBF00BD08UL,
    0x45670123UL, 0x40022000UL, 0xB510490FUL, 0x4B0F461CUL, 0xF103604BUL, 0x604B3388UL,
    0xFFDCF7FFUL, 0xF043690BUL, 0x610B0302UL, 0x690B6148UL, 0x0340F043UL, 0xF7FF610BUL,
    0x690BFFD1UL, 0x0302F023UL, 0x690B610BUL, 0x0380F043UL, 0x2300610BUL, 0xBD106023UL,
    0x40022000UL, 0x45670123UL, 0x4614B570UL, 0x461E4D15UL, 0xF0244B15UL, 0x606B0401UL,
    0x3388F103UL, 0xF7FF606BUL, 0x692BFFB5UL, 0xF0434404UL, 0x612B0301UL, 0xF10142A0UL,
    0xD10B0102UL, 0x69134A0BUL, 0x0301F023UL, 0x69136113UL, 0x0380F043UL, 0x23006113UL,
    0xBD706033UL, 0x2C01F811UL, 0x3C02F811UL, 0x2302EA43UL, 0x3B02F820UL, 0xFF96F7FFUL,
    0xBF00E7E4UL, 0x40022000UL, 0x45670123UL, 0x440AB530UL, 0x42911A40UL, 0x2200D102UL,
    0xBD30601AUL, 0xF8115C45UL, 0x42A54B01UL, 0x2201D0F5UL, 0xFFFFE7F6UL
};

#ifdef __cplusplus
}
#endif

#endif /* __F103_BLOB_H */
