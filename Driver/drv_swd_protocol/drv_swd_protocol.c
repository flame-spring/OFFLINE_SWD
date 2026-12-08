/* ============================================================================
 * @file    drv_swd_protocol.c
 * @brief   Driver 层 - SWD 协议引擎实现
 * @note    严格遵守 ARM SWD 协议：请求 8bit(LSB first) + Turnaround + ACK 3bit
 *          + 数据 32bit(LSB first) + 奇偶位。所有收发都在临界区内完成。
 *          DP 寄存器地址：0=IDCODE, 4=CTRL/STAT, 8=SELECT, 0xC=RDBUFF
 *          AP 寄存器地址：0=CSW, 4=TAR, 0xC=DRW, 0xFC=IDR
 * ========================================================================== */
#include "drv_swd_protocol.h"
#include "hal_swd.h"
#include "hal_delay.h"

/* ---------------- 内部状态与常量 ---------------- */
static uint8_t s_connected = 0U;   /* 连接标志，connect 成功后置 1 */
static uint8_t s_fast_clock_active = 0U;
static uint8_t s_last_ack = 0U;
static uint8_t s_line_test = 0U;
static uint8_t s_connect_acks[3];
static uint8_t s_phase_acks[1][3];
static uint8_t s_phase_power_ack[1];
static uint8_t s_phase_power_status[1];
static uint32_t s_phase_ctrlstat[1];
static uint32_t s_phase_power_echo[1];
static uint8_t s_phase_power_parity[1];
static uint32_t s_last_write_echo;
static uint8_t s_last_write_parity;
static uint8_t s_fail_stage = 0U;

/* JTAG->SWD 切换序列，按 LSB first 发送，值为 0xE79E */
#define SWD_JTAG2SWD_SEQ   (0xE79EU)
/* Line Reset 需要的连续高电平时钟数，协议要求 >=50，取 64 留余量 */
#define SWD_LINE_RESET_CLK (64U)
/* WAIT 应答最大重试次数 */
#define SWD_ABORT_CLEAR_ALL (0x1EUL)
#define SWD_IDLE_CLK       (8U)
#define SWD_WAIT_RETRIES   (32U)
#define SWD_CONNECT_RETRIES (3U)
#define SWD_F103_DPIDR_MASK (0x0FFFFFFFUL)
#define SWD_F103_DPIDR_VALUE (0x0BA01477UL)
#define SWD_CONNECT_CLOCK_HZ (100000UL)
#define SWD_PROGRAM_CLOCK_HZ (1000000UL)
#define SWD_PROGRAM_CLOCK_2MHZ_HZ (2000000UL)
#define SWD_PROGRAM_CLOCK_5MHZ_HZ (5000000UL)
#define SWD_PROGRAM_CLOCK_10MHZ_HZ (10000000UL)

/* DP 寄存器地址宏 */
#define DP_ABORT    (0x0U)
#define DP_CTRLSTAT (0x4U)
#define DP_SELECT   (0x8U)
#define DP_RDBUFF   (0xCU)
#define DP_PWRUP_REQ (0x50000000UL)
#define DP_PWRUP_ACK (0xA0000000UL)
#define DP_POWER_RETRIES (1000U)

/* AP 寄存器地址宏 */
#define AP_CSW  (0x0U)
#define AP_TAR  (0x4U)
#define AP_DRW  (0xCU)
#define AP_IDR  (0xFCU)

/* MEM-AP CSW 配置：地址自动自增 + 32bit 访问 */
#define AP_CSW_VAL (0x23000052UL)
#define AP_CSW_HALFWORD (0x23000051UL)

/* ---------------- 内部函数声明 ---------------- */
static uint8_t swd_parity(uint32_t value);
static void    swd_line_reset(void);
static void    swd_idle_clocks(void);
static void    swd_switch_to_swd(void);
static void    swd_send_request(uint8_t apndp, uint8_t rnw, uint8_t addr2);
static drv_swd_ack_t swd_read_ack(void);
static drv_swd_status_t swd_transfer(uint8_t apndp, uint8_t rnw, uint8_t addr2,
                                     uint32_t *p_data, uint32_t *p_rdbuff);
static drv_swd_status_t swd_transfer_once(uint8_t apndp, uint8_t rnw,
                                          uint8_t addr2, uint32_t *p_data);

/* 计算 32bit 数据的偶校验位（1 的个数为奇则置 1） */
static uint8_t swd_parity(uint32_t value)
{
    value ^= value >> 16;
    value ^= value >> 8;
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;
    return (uint8_t)(value & 1UL);
}

/* Line Reset：SWDIO 保持高，连续给 >=50 个 SWCLK 脉冲，使目标 TAP 状态机复位 */
static void swd_line_reset(void)
{
    uint32_t i;

    HAL_SWD_IoOutput();
    HAL_SWD_IoSetHigh();
    for (i = 0U; i < SWD_LINE_RESET_CLK; i++)
    {
        HAL_SWD_ClkPulse();
    }
}

static void swd_idle_clocks(void)
{
    uint32_t i;

    HAL_SWD_IoOutput();
    HAL_SWD_IoWriteBit(0U);
    for (i = 0U; i < SWD_IDLE_CLK; i++)
    {
        HAL_SWD_ClkPulse();
    }
}

static void swd_switch_to_swd(void)
{
    uint32_t primask = HAL_SWD_EnterCritical();
    uint8_t i;

    swd_line_reset();
    HAL_SWD_IoOutput();
    for (i = 0U; i < 16U; i++)
    {
        HAL_SWD_IoWriteBit((uint8_t)((SWD_JTAG2SWD_SEQ >> i) & 1U));
        HAL_SWD_ClkPulse();
    }
    swd_line_reset();
    swd_idle_clocks();
    HAL_SWD_ExitCritical(primask);
}

/* 发送 8bit 请求头：Start(1) + APnDP + RnW + A[2:3] + Parity + Stop(0) + Park(1)，LSB first */
static void swd_send_request(uint8_t apndp, uint8_t rnw, uint8_t addr2)
{
    uint8_t req;
    uint8_t i;

    /* bit0=1(Start), bit1=APnDP, bit2=RnW, bit3~4=地址A[2:3] */
    req = (uint8_t)(0x01U | ((apndp & 1U) << 1) |
                    ((rnw & 1U) << 2) | ((addr2 & 0x3U) << 3));
    /* bit5=偶校验（覆盖 bit1~bit4），bit6=0(Stop)，bit7=1(Park) */
    req |= (uint8_t)(swd_parity((uint32_t)(req >> 1)) << 5);
    req |= 0x80U;

    HAL_SWD_IoOutput();
    for (i = 0U; i < 8U; i++)
    {
        HAL_SWD_IoWriteBit((uint8_t)(req & 0x01U));
        req >>= 1;
        HAL_SWD_ClkPulse();
    }
    /* One released turnaround cycle precedes ACK on every request. */
    HAL_SWD_IoInput();
    HAL_SWD_ClkPulse();
}

/* Sample ACK while SWCLK is low, matching the reference SW_DP.c. */
static drv_swd_ack_t swd_read_ack(void)
{
    uint8_t ack = 0U;
    uint8_t i;

    for (i = 0U; i < 3U; i++)
    {
        /* Each read clocks low, samples, then returns SWCLK high. */
        ack |= (uint8_t)(HAL_SWD_ClkReadBit() << i);
    }
    return (drv_swd_ack_t)ack;
}

/*
 * 核心事务：发请求 -> 收 ACK -> 传数据 -> 收奇偶位
 * apndp: 0=DP, 1=AP；rnw: 1=读, 0=写；addr2: 2bit寄存器地址
 * p_data: 读时输出数据 / 写时输入数据
 * p_rdbuff: 读事务时，RDBUFF 的值需在下一个事务取得，这里先占位
 */
static drv_swd_status_t swd_transfer_once(uint8_t apndp, uint8_t rnw,
                                          uint8_t addr2, uint32_t *p_data)
{
    drv_swd_ack_t ack;
    uint32_t data = 0U;
    uint32_t i;
    uint8_t bit;
    uint8_t par_recv;
    uint32_t primask;

    primask = HAL_SWD_EnterCritical();   /* 整个事务关中断，保证时序连续 */

    swd_send_request(apndp, rnw, addr2);
    ack = swd_read_ack();
    s_last_ack = (uint8_t)ack;

    if (ack != DRV_SWD_ACK_OK)
    {
        /* A failed request has no data phase. Release before driving idle. */
        HAL_SWD_ClkPulse();
        swd_idle_clocks();
        HAL_SWD_ExitCritical(primask);
        if (ack == DRV_SWD_ACK_WAIT)
        {
            return DRV_SWD_ERR_TIMEOUT;
        }
        return (ack == DRV_SWD_ACK_FAULT) ?
               DRV_SWD_ERR_FAULT : DRV_SWD_ERR_ACK;
    }

    if (rnw)
    {
        /* 读数据：目标驱动，主机采样 32bit LSB first */
        HAL_SWD_IoInput();
        for (i = 0U; i < 32U; i++)
        {
            bit = HAL_SWD_ClkReadBit();
            data |= ((uint32_t)bit << i);
        }
        /* 读奇偶位 */
        par_recv = HAL_SWD_ClkReadBit();
        HAL_SWD_ClkPulse();  /* Read turnaround before the next request. */
        if (par_recv != swd_parity(data))
        {
            swd_idle_clocks();
            HAL_SWD_ExitCritical(primask);
            return DRV_SWD_ERR_PAR;
        }
        if (p_data != (uint32_t *)0)
        {
            *p_data = data;
        }
    }
    else
    {
        /* 写数据：主机驱动 32bit LSB first */
        data = (p_data != (uint32_t *)0) ? *p_data : 0U;
        s_last_write_echo = 0U;
        /* Target releases SWDIO for one cycle before host writes data. */
        HAL_SWD_ClkPulse();
        HAL_SWD_IoOutput();
        for (i = 0U; i < 32U; i++)
        {
            bit = HAL_SWD_ClkWriteReadBit(
                (uint8_t)((data >> i) & 1UL));
            s_last_write_echo |= (uint32_t)bit << i;
        }
        /* 写奇偶位 */
        s_last_write_parity = HAL_SWD_ClkWriteReadBit(
            swd_parity(data));
    }

    swd_idle_clocks();
    HAL_SWD_ExitCritical(primask);
    return DRV_SWD_OK;
}

static drv_swd_status_t swd_transfer(uint8_t apndp, uint8_t rnw,
                                     uint8_t addr2, uint32_t *p_data,
                                     uint32_t *p_rdbuff)
{
    drv_swd_status_t st;
    uint32_t i;

    (void)p_rdbuff;
    for (i = 0U; i < SWD_WAIT_RETRIES; i++)
    {
        st = swd_transfer_once(apndp, rnw, addr2, p_data);
        if (st != DRV_SWD_ERR_TIMEOUT)
        {
            if (st != DRV_SWD_OK)
            {
                HAL_SWD_SetClockHz(SWD_CONNECT_CLOCK_HZ);
                s_fast_clock_active = 0U;
            }
            return st;
        }
        HAL_Delay_us(10U);
    }
    HAL_SWD_SetClockHz(SWD_CONNECT_CLOCK_HZ);
    s_fast_clock_active = 0U;
    return DRV_SWD_ERR_TIMEOUT;
}

/* ---------------- 对外接口实现 ---------------- */

void drv_swd_init(void)
{
    uint32_t phase;
    uint32_t op;

    HAL_Delay_Init();
    HAL_SWD_PhysInit();
    HAL_SWD_IoWriteBit(0U);
    HAL_Delay_us(5U);
    s_line_test = HAL_SWD_IoReadBit();
    HAL_SWD_IoWriteBit(1U);
    HAL_Delay_us(5U);
    s_line_test |= (uint8_t)(HAL_SWD_IoReadBit() << 1U);
    s_connected = 0U;
    s_fast_clock_active = 0U;
    s_last_ack = 0U;
    s_fail_stage = 0U;
    s_connect_acks[0] = 0U;
    s_connect_acks[1] = 0U;
    s_connect_acks[2] = 0U;
    /* Use the single turnaround cycle from the reference SW_DP.c. */
    for (phase = 0U; phase < 1U; phase++)
    {
        for (op = 0U; op < 3U; op++) { s_phase_acks[phase][op] = 0U; }
        s_phase_power_ack[phase] = 0U;
        s_phase_power_status[phase] = (uint8_t)DRV_SWD_ERR_NOTINIT;
        s_phase_ctrlstat[phase] = 0U;
        s_phase_power_echo[phase] = 0U;
        s_phase_power_parity[phase] = 0U;
    }
}

void drv_swd_set_fast_clock(void)
{
    if (s_connected != 0U)
    {
        HAL_SWD_SetClockHz(SWD_PROGRAM_CLOCK_HZ);
        s_fast_clock_active = 1U;
    }
}

void drv_swd_set_2mhz_clock(void)
{
    if (s_connected != 0U)
    {
        HAL_SWD_SetClockHz(SWD_PROGRAM_CLOCK_2MHZ_HZ);
        s_fast_clock_active = 1U;
    }
}

void drv_swd_set_5mhz_clock(void)
{
    if (s_connected != 0U)
    {
        HAL_SWD_SetClockHz(SWD_PROGRAM_CLOCK_5MHZ_HZ);
        s_fast_clock_active = 1U;
    }
}

void drv_swd_set_10mhz_clock(void)
{
    if (s_connected != 0U)
    {
        HAL_SWD_SetClockHz(SWD_PROGRAM_CLOCK_10MHZ_HZ);
        s_fast_clock_active = 1U;
    }
}

void drv_swd_set_slow_clock(void)
{
    HAL_SWD_SetClockHz(SWD_CONNECT_CLOCK_HZ);
    s_fast_clock_active = 0U;
}

uint8_t drv_swd_fast_clock_active(void)
{
    return s_fast_clock_active;
}

void drv_swd_phase_acks(uint8_t phase, uint8_t *acks)
{
    uint32_t i;

    if ((phase >= 1U) || (acks == (uint8_t *)0)) { return; }
    for (i = 0U; i < 3U; i++) { acks[i] = s_phase_acks[phase][i]; }
}

void drv_swd_phase_power(uint8_t phase, uint8_t *ack,
                          uint8_t *status, uint32_t *ctrlstat)
{
    if (phase >= 1U) { return; }
    if (ack != (uint8_t *)0) { *ack = s_phase_power_ack[phase]; }
    if (status != (uint8_t *)0) { *status = s_phase_power_status[phase]; }
    if (ctrlstat != (uint32_t *)0)
    {
        *ctrlstat = s_phase_ctrlstat[phase];
    }
}

void drv_swd_phase_echo(uint8_t phase, uint32_t *data,
                         uint8_t *parity)
{
    if (phase >= 1U) { return; }
    if (data != (uint32_t *)0) { *data = s_phase_power_echo[phase]; }
    if (parity != (uint8_t *)0)
    {
        *parity = s_phase_power_parity[phase];
    }
}

uint8_t drv_swd_last_ack(void)
{
    return s_last_ack;
}

uint8_t drv_swd_line_test(void)
{
    return s_line_test;
}

uint8_t drv_swd_fail_stage(void)
{
    return s_fail_stage;
}

void drv_swd_connect_acks(uint8_t *first, uint8_t *abort_ack,
                           uint8_t *retry)
{
    if (first != (uint8_t *)0) { *first = s_connect_acks[0]; }
    if (abort_ack != (uint8_t *)0) { *abort_ack = s_connect_acks[1]; }
    if (retry != (uint8_t *)0) { *retry = s_connect_acks[2]; }
}

drv_swd_status_t drv_swd_connect(uint32_t *p_idcode)
{
    uint32_t idcode = 0U;
    uint32_t ctrlstat = 0U;
    uint32_t abort_value = SWD_ABORT_CLEAR_ALL;
    uint32_t power_request = DP_PWRUP_REQ;
    uint32_t i;
    uint8_t phase;
    uint8_t attempt;
    drv_swd_status_t st = DRV_SWD_ERR_ACK;

    s_connected = 0U;
    for (phase = 0U; phase < 1U; phase++)
    {
        for (attempt = 0U; attempt < SWD_CONNECT_RETRIES; attempt++)
        {
            s_connect_acks[0] = 0U;
            s_connect_acks[1] = 0U;
            s_connect_acks[2] = 0U;
            swd_switch_to_swd();
            s_fail_stage = 1U;
            st = swd_transfer(0U, 1U, 0U, &idcode, (uint32_t *)0);
            s_connect_acks[0] = s_last_ack;
            s_phase_acks[phase][0] = s_last_ack;
            if ((st != DRV_SWD_OK) ||
                ((idcode & SWD_F103_DPIDR_MASK) != SWD_F103_DPIDR_VALUE))
            {
                if (st == DRV_SWD_OK) { st = DRV_SWD_ERR_ACK; }
                continue;
            }
            s_fail_stage = 2U;
            st = swd_transfer(0U, 0U, 0U, &abort_value,
                              (uint32_t *)0);
            s_connect_acks[1] = s_last_ack;
            s_phase_acks[phase][1] = s_last_ack;
            if (st != DRV_SWD_OK) { continue; }

            /* Select DP bank zero before accessing CTRL/STAT. */
            s_fail_stage = 3U;
            ctrlstat = 0U;
            st = swd_transfer(0U, 0U, (uint8_t)(DP_SELECT >> 2U),
                              &ctrlstat, (uint32_t *)0);
            if (st != DRV_SWD_OK) { continue; }

            s_fail_stage = 3U;
            st = swd_transfer(0U, 0U, (uint8_t)(DP_CTRLSTAT >> 2U),
                              &power_request, (uint32_t *)0);
            s_connect_acks[2] = s_last_ack;
            s_phase_acks[phase][2] = s_last_ack;
            if (st == DRV_SWD_OK)
            {
                s_phase_power_echo[phase] = s_last_write_echo;
                s_phase_power_parity[phase] = s_last_write_parity;
            }
            if (st != DRV_SWD_OK) { continue; }

            s_fail_stage = 4U;
            for (i = 0U; i < DP_POWER_RETRIES; i++)
            {
                st = swd_transfer(0U, 1U,
                                  (uint8_t)(DP_CTRLSTAT >> 2U),
                                  &ctrlstat, (uint32_t *)0);
                s_phase_power_ack[phase] = s_last_ack;
                s_phase_power_status[phase] = (uint8_t)st;
                if (st == DRV_SWD_OK)
                {
                    s_phase_ctrlstat[phase] = ctrlstat;
                }
                if (st != DRV_SWD_OK) { break; }
                if ((ctrlstat & DP_PWRUP_ACK) == DP_PWRUP_ACK)
                {
                    s_connected = 1U;
                    s_fail_stage = 0U;
                    if (p_idcode != (uint32_t *)0) { *p_idcode = idcode; }
                    return DRV_SWD_OK;
                }
                HAL_Delay_us(100U);
            }
            if (st == DRV_SWD_OK)
            {
                st = DRV_SWD_ERR_TIMEOUT;
                s_phase_power_status[phase] = (uint8_t)st;
            }
        }
    }
    return st;
}

drv_swd_status_t drv_swd_read_dp(uint8_t addr, uint32_t *p_data)
{
    if (!s_connected)
    {
        return DRV_SWD_ERR_NOTINIT;
    }
    return swd_transfer(0U, 1U, (uint8_t)((addr >> 2U) & 0x3U),
                        p_data, (uint32_t *)0);
}

drv_swd_status_t drv_swd_write_dp(uint8_t addr, uint32_t data)
{
    if (!s_connected)
    {
        return DRV_SWD_ERR_NOTINIT;
    }
    return swd_transfer(0U, 0U, (uint8_t)((addr >> 2U) & 0x3U),
                        &data, (uint32_t *)0);
}

drv_swd_status_t drv_swd_read_ap(uint8_t ap, uint8_t addr, uint32_t *p_data)
{
    drv_swd_status_t st;
    uint32_t select;
    uint32_t rdbuff;

    if (!s_connected)
    {
        return DRV_SWD_ERR_NOTINIT;
    }

    /* Select the AP and register bank before each access. */
    select = ((uint32_t)ap << 24U) | ((uint32_t)addr & 0xF0UL);
    st = drv_swd_write_dp(DP_SELECT, select);
    if (st != DRV_SWD_OK)
    {
        return st;
    }

    /* 发起 AP 读（数据会锁存在 RDBUFF） */
    st = swd_transfer(1U, 1U, (uint8_t)((addr >> 2) & 0x3U),
                      &rdbuff, (uint32_t *)0);
    if (st != DRV_SWD_OK)
    {
        return st;
    }

    /* 读 RDBUFF 取回真正的 AP 数据 */
    return drv_swd_read_dp(DP_RDBUFF, p_data);
}

drv_swd_status_t drv_swd_write_ap(uint8_t ap, uint8_t addr, uint32_t data)
{
    drv_swd_status_t st;
    uint32_t select;

    if (!s_connected)
    {
        return DRV_SWD_ERR_NOTINIT;
    }

    select = ((uint32_t)ap << 24U) | ((uint32_t)addr & 0xF0UL);
    st = drv_swd_write_dp(DP_SELECT, select);
    if (st != DRV_SWD_OK)
    {
        return st;
    }
    return swd_transfer(1U, 0U, (uint8_t)((addr >> 2) & 0x3U),
                        &data, (uint32_t *)0);
}

drv_swd_status_t drv_swd_write_mem32(uint32_t addr, uint32_t data)
{
    drv_swd_status_t st;

    /* Configure CSW for each 32-bit access. */
    s_fail_stage = 3U;
    st = drv_swd_write_ap(0U, AP_CSW, AP_CSW_VAL);
    if (st != DRV_SWD_OK) { return st; }
    /* 写目标地址到 TAR */
    s_fail_stage = 4U;
    st = drv_swd_write_ap(0U, AP_TAR, addr);
    if (st != DRV_SWD_OK) { return st; }
    /* 写数据到 DRW，硬件自动按 TAR 地址写入 */
    s_fail_stage = 5U;
    st = drv_swd_write_ap(0U, AP_DRW, data);
    if (st == DRV_SWD_OK) { s_fail_stage = 0U; }
    return st;
}

drv_swd_status_t drv_swd_write_mem16(uint32_t addr, uint16_t data)
{
    drv_swd_status_t st;
    uint32_t lane_data;

    if ((addr & 1UL) != 0UL) { return DRV_SWD_ERR_VERIFY; }
    lane_data = (uint32_t)data << ((addr & 2UL) * 8UL);
    s_fail_stage = 3U;
    st = drv_swd_write_ap(0U, AP_CSW, AP_CSW_HALFWORD);
    if (st != DRV_SWD_OK) { return st; }
    s_fail_stage = 4U;
    st = drv_swd_write_ap(0U, AP_TAR, addr);
    if (st != DRV_SWD_OK) { return st; }
    s_fail_stage = 5U;
    st = drv_swd_write_ap(0U, AP_DRW, lane_data);
    if (st == DRV_SWD_OK) { s_fail_stage = 0U; }
    return st;
}

drv_swd_status_t drv_swd_read_mem32(uint32_t addr, uint32_t *p_data)
{
    drv_swd_status_t st;

    s_fail_stage = 3U;
    st = drv_swd_write_ap(0U, AP_CSW, AP_CSW_VAL);
    if (st != DRV_SWD_OK) { return st; }
    s_fail_stage = 4U;
    st = drv_swd_write_ap(0U, AP_TAR, addr);
    if (st != DRV_SWD_OK) { return st; }
    /* drv_swd_read_ap already fetches this AP read via DP RDBUFF. */
    s_fail_stage = 6U;
    st = drv_swd_read_ap(0U, AP_DRW, p_data);
    if (st == DRV_SWD_OK) { s_fail_stage = 0U; }
    return st;
}
