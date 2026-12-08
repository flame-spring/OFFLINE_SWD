/* ============================================================================
 * @file    drv_swd_protocol.h
 * @brief   Driver 层 - SWD 协议引擎接口（DP/AP 访问）
 * @note    依赖 HAL 层位翻转，实现 Line Reset / JTAG-SWD 切换 / DP-AP 读写。
 *          这里不碰 Flash 算法，只负责把目标调试口"连通并可访问寄存器"。
 * ========================================================================== */
#ifndef __DRV_SWD_PROTOCOL_H
#define __DRV_SWD_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* SWD 应答码（ARM SWD ACK 编码） */
typedef enum
{
    DRV_SWD_ACK_OK    = 1U,   /* 应答成功 */
    DRV_SWD_ACK_WAIT  = 2U,   /* 目标忙，需重试 */
    DRV_SWD_ACK_FAULT = 4U,   /* 目标访问错误 */
    DRV_SWD_ACK_NONE  = 0U    /* 无应答（未连接/引脚错） */
} drv_swd_ack_t;

/* SWD 操作结果 */
typedef enum
{
    DRV_SWD_OK       = 0U,    /* 成功 */
    DRV_SWD_ERR_ACK  = 1U,    /* ACK 非 OK */
    DRV_SWD_ERR_PAR  = 2U,    /* 奇偶校验错 */
    DRV_SWD_ERR_TIMEOUT = 3U, /* 重试超时 */
    DRV_SWD_ERR_NOTINIT = 4U, /* 未连接 */
    DRV_SWD_ERR_VERIFY  = 5U, /* 校验失败 */
    DRV_SWD_ERR_FAULT   = 6U  /* 目标返回 FAULT */
} drv_swd_status_t;

/**
 * @brief  初始化 SWD 协议引擎（底层 GPIO + 延时）
 */
void drv_swd_init(void);
void drv_swd_set_fast_clock(void);
void drv_swd_set_2mhz_clock(void);
void drv_swd_set_5mhz_clock(void);
void drv_swd_set_10mhz_clock(void);
void drv_swd_set_slow_clock(void);
uint8_t drv_swd_fast_clock_active(void);

/**
 * @brief  连接目标：Line Reset + JTAG->SWD 切换 + 读 IDCODE
 * @param  p_idcode: 输出，目标 IDCODE（可为 NULL）
 * @retval DRV_SWD_OK 表示连接成功
 */
drv_swd_status_t drv_swd_connect(uint32_t *p_idcode);
uint8_t drv_swd_last_ack(void);
uint8_t drv_swd_line_test(void);
uint8_t drv_swd_fail_stage(void);
void drv_swd_connect_acks(uint8_t *first, uint8_t *abort_ack,
                           uint8_t *retry);
void drv_swd_phase_acks(uint8_t phase, uint8_t *acks);
void drv_swd_phase_power(uint8_t phase, uint8_t *ack,
                          uint8_t *status, uint32_t *ctrlstat);
void drv_swd_phase_echo(uint8_t phase, uint32_t *data,
                         uint8_t *parity);

/**
 * @brief  读 DP 寄存器
 * @param  addr: DP 寄存器地址（2bit，如 0=IDCODE, 4=CTRL/STAT, 0xC=RDBUFF）
 * @param  p_data: 输出读到的 32bit 值
 */
drv_swd_status_t drv_swd_read_dp(uint8_t addr, uint32_t *p_data);

/**
 * @brief  写 DP 寄存器
 */
drv_swd_status_t drv_swd_write_dp(uint8_t addr, uint32_t data);

/**
 * @brief  读 AP 寄存器（自动经 SELECT + RDBUFF）
 * @param  ap: AP 序号（通常 0）
 * @param  addr: AP 寄存器地址（如 0x00=CSW, 0x04=TAR, 0x0C=DRW, 0xFC=IDR）
 */
drv_swd_status_t drv_swd_read_ap(uint8_t ap, uint8_t addr, uint32_t *p_data);

/**
 * @brief  写 AP 寄存器
 */
drv_swd_status_t drv_swd_write_ap(uint8_t ap, uint8_t addr, uint32_t data);

/**
 * @brief  通过 AP 向目标内存地址写一个 32bit 字（供 Flash 算法装载用）
 */
drv_swd_status_t drv_swd_write_mem32(uint32_t addr, uint32_t data);
drv_swd_status_t drv_swd_write_mem16(uint32_t addr, uint16_t data);

/**
 * @brief  通过 AP 从目标内存地址读一个 32bit 字
 */
drv_swd_status_t drv_swd_read_mem32(uint32_t addr, uint32_t *p_data);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_SWD_PROTOCOL_H */
