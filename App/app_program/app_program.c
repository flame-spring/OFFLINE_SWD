/* ============================================================================
 * @file    app_program.c
 * @brief   App 层 - 烧录流程状态机实现（业务编排核心）
 * @note    这是全工程唯一"知道完整业务流程"的地方，它只调用下层接口：
 *          BSP（灯语/按键） + Driver（固件/SWD/Flash/SD锁）。
 *          下层之间互不依赖，全部通过本层编排，符合严格分层。
 * ========================================================================== */
#include "app_program.h"
#include "bsp_led.h"
#include "drv_sdcard.h"
#include "drv_firmware.h"
#include "drv_swd_protocol.h"
#include "drv_flash_algo.h"
#include "drv_debug.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>      /* printf 声明，避免隐式声明告警 */

/* The programmer holds at most 64 KiB of the target image in RAM. */
#define APP_FW_BUF_MAX  (64U * 1024U)
#define APP_F103_DBGMCU_IDCODE (0xE0042000UL)
#define APP_F103_FLASH_SIZE    (0x1FFFF7E0UL)
#define APP_F103_DEVICE_ID     (0x410UL)
#define APP_DEVICE_ID_MASK     (0xFFFUL)
#define APP_FAST_CHECK_COUNT   (2U)
static uint8_t s_fw_buf[APP_FW_BUF_MAX];

/* 烧录状态 */
typedef enum
{
    ST_IDLE = 0U,       /* 待机，慢闪 */
    ST_PREPARE,         /* 申请卡锁 + 挂载 + 打开固件 */
    ST_CONNECT,         /* SWD 连接目标 + 读 IDCODE + 匹配算法 */
    ST_PROGRAM,         /* 擦除 + 写入 + 校验（一次性在 Driver 完成） */
    ST_SUCCESS,         /* 成功，常亮 */
    ST_FAILED           /* 失败，急闪 */
} program_state_t;

static program_state_t s_state = ST_IDLE;
static uint8_t s_start_req = 0U;    /* 启动请求标志（按键置位） */
static uint16_t s_result_delay = 0U;/* 结果保持计时（10ms 一 tick，300=3秒） */
static const drv_flash_algo_t *s_algo = (const drv_flash_algo_t *)0; /* 缓存匹配到的算法 */
static uint32_t s_fw_size = 0U;     /* 缓存固件大小 */
static uint32_t s_target_device_id = 0U;
static uint32_t s_target_flash_kib = 0U;
static uint8_t s_using_10mhz = 0U;
static uint8_t s_using_5mhz = 0U;
static uint8_t s_using_2mhz = 0U;

/* 失败统一收尾：关文件、解锁、亮红灯、启动回退计时 */
static void program_fail(const char *msg, int code)
{
    printf("[PROG] %s (code=%d)\r\n", msg, code);
    drv_firmware_close();
    drv_sdcard_unlock();
    bsp_led_set_mode(BSP_LED_BURST);
    s_state = ST_FAILED;
    s_result_delay = 300U;
}

static drv_swd_status_t revalidate_target_at_slow_clock(void)
{
    drv_swd_status_t st;
    uint32_t idcode;
    uint32_t device_id;
    uint32_t flash_kib;

    if (s_algo == (const drv_flash_algo_t *)0)
    {
        return DRV_SWD_ERR_NOTINIT;
    }
    drv_swd_init();
    st = drv_swd_connect(&idcode);
    if (st != DRV_SWD_OK) { return st; }
    if ((idcode & s_algo->idcode_mask) != s_algo->idcode_value)
    {
        return DRV_SWD_ERR_VERIFY;
    }
    st = drv_swd_read_mem32(APP_F103_DBGMCU_IDCODE, &device_id);
    if (st != DRV_SWD_OK) { return st; }
    st = drv_swd_read_mem32(APP_F103_FLASH_SIZE, &flash_kib);
    if (st != DRV_SWD_OK) { return st; }
    if ((device_id != s_target_device_id) ||
        ((flash_kib & 0xFFFFUL) != s_target_flash_kib))
    {
        return DRV_SWD_ERR_VERIFY;
    }
    return DRV_SWD_OK;
}

static uint8_t fast_clock_is_stable(void)
{
    drv_swd_status_t st;
    uint32_t device_id;
    uint32_t flash_kib;
    uint32_t i;

    for (i = 0U; i < APP_FAST_CHECK_COUNT; i++)
    {
        st = drv_swd_read_mem32(APP_F103_DBGMCU_IDCODE, &device_id);
        if ((st != DRV_SWD_OK) ||
            (drv_swd_fast_clock_active() == 0U) ||
            (device_id != s_target_device_id))
        {
            return 0U;
        }
        st = drv_swd_read_mem32(APP_F103_FLASH_SIZE, &flash_kib);
        if ((st != DRV_SWD_OK) ||
            (drv_swd_fast_clock_active() == 0U) ||
            ((flash_kib & 0xFFFFUL) != s_target_flash_kib))
        {
            return 0U;
        }
    }
    return 1U;
}

static drv_swd_status_t select_program_clock(void)
{
    drv_swd_status_t st;

    s_using_10mhz = 0U;
    s_using_5mhz = 0U;
    s_using_2mhz = 0U;
    drv_swd_set_10mhz_clock();
    if (fast_clock_is_stable() != 0U)
    {
        s_using_10mhz = 1U;
        printf("[PROG] SWD使用10MHz档\r\n");
        return DRV_SWD_OK;
    }
    st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }

    drv_swd_set_5mhz_clock();
    if (fast_clock_is_stable() != 0U)
    {
        s_using_5mhz = 1U;
        printf("[PROG] SWD使用5MHz档\r\n");
        return DRV_SWD_OK;
    }
    st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }

    drv_swd_set_2mhz_clock();
    if (fast_clock_is_stable() != 0U)
    {
        s_using_2mhz = 1U;
        printf("[PROG] SWD使用2MHz档\r\n");
        return DRV_SWD_OK;
    }
    st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }

    drv_swd_set_fast_clock();
    if (fast_clock_is_stable() != 0U)
    {
        printf("[PROG] SWD使用1MHz档\r\n");
        return DRV_SWD_OK;
    }
    st = revalidate_target_at_slow_clock();
    if (st == DRV_SWD_OK)
    {
        printf("[PROG] SWD使用100kHz档\r\n");
    }
    return st;
}

static uint8_t swd_transport_failed(drv_swd_status_t status)
{
    return ((status == DRV_SWD_ERR_ACK) ||
            (status == DRV_SWD_ERR_PAR) ||
            (status == DRV_SWD_ERR_TIMEOUT) ||
            (status == DRV_SWD_ERR_FAULT)) ? 1U : 0U;
}

static drv_swd_status_t retry_program_at_1mhz(void);
static drv_swd_status_t retry_program_at_2mhz(void);

static drv_swd_status_t retry_program_at_5mhz(void)
{
    drv_swd_status_t st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }
    drv_swd_set_5mhz_clock();
    if (fast_clock_is_stable() == 0U)
    {
        drv_swd_set_slow_clock();
        return retry_program_at_2mhz();
    }
    printf("[PROG] 10MHz通信失败，降至5MHz重试\r\n");
    s_using_5mhz = 1U;
    return drv_flash_program(s_algo, s_fw_buf, s_fw_size);
}

static drv_swd_status_t retry_program_at_2mhz(void)
{
    drv_swd_status_t st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }
    drv_swd_set_2mhz_clock();
    if (fast_clock_is_stable() == 0U)
    {
        drv_swd_set_slow_clock();
        return retry_program_at_1mhz();
    }
    printf("[PROG] 5MHz通信失败，降至2MHz重试\r\n");
    s_using_2mhz = 1U;
    return drv_flash_program(s_algo, s_fw_buf, s_fw_size);
}

static drv_swd_status_t retry_program_at_1mhz(void)
{
    drv_swd_status_t st = revalidate_target_at_slow_clock();
    if (st != DRV_SWD_OK) { return st; }
    drv_swd_set_fast_clock();
    if (fast_clock_is_stable() == 0U)
    {
        drv_swd_set_slow_clock();
        return DRV_SWD_ERR_VERIFY;
    }
    printf("[PROG] 2MHz通信失败，降至1MHz重试\r\n");
    return drv_flash_program(s_algo, s_fw_buf, s_fw_size);
}

void app_program_init(void)
{
    s_state = ST_IDLE;
    s_start_req = 0U;
    s_result_delay = 0U;
    s_algo = (const drv_flash_algo_t *)0;
    s_fw_size = 0U;
    s_target_device_id = 0U;
    s_target_flash_kib = 0U;
    s_using_10mhz = 0U;
    s_using_5mhz = 0U;
    s_using_2mhz = 0U;
    bsp_led_set_mode(BSP_LED_SLOW);   /* 待机：慢闪 */
}

void app_program_on_key(uint8_t evt_short)
{
    /* 只有待机态接受启动请求，烧录中按键无效 */
    if ((evt_short != 0U) && (s_state == ST_IDLE))
    {
        s_start_req = 1U;
    }
}

void app_program_task(void)
{
    uint32_t idcode;
    uint32_t offset;
    uint32_t got;

    /* ---------- 结果状态：延时后回待机 ---------- */
    if ((s_state == ST_SUCCESS) || (s_state == ST_FAILED))
    {
        if (s_result_delay > 0U)
        {
            s_result_delay--;
        }
        else
        {
            s_state = ST_IDLE;
            bsp_led_set_mode(BSP_LED_SLOW);
        }
        return;
    }

    /* ---------- 待机：等按键 ---------- */
    if (s_state == ST_IDLE)
    {
        if (s_start_req != 0U)
        {
            s_start_req = 0U;
            s_state = ST_PREPARE;
            bsp_led_set_mode(BSP_LED_FAST);   /* 烧录中：快闪 */
        }
        return;
    }

    /* ---------- 准备：拿 SD 卡独占锁 + 打开固件 ---------- */
    if (s_state == ST_PREPARE)
    {
        /* 先拿锁，拿不到说明 USB 正在传文件，下一 tick 再试 */
        if (drv_sdcard_lock() == 0U)
        {
            return;
        }
        /* 持锁期间 USB MSC 会被挡在外面，FatFs 可安全读卡 */
        if (drv_firmware_mount() != DRV_FW_OK)
        {
            program_fail("TF卡挂载失败", 0);
            return;
        }
        if (drv_firmware_open(&s_fw_size) != DRV_FW_OK)
        {
            program_fail("找不到 FW.BIN", 0);
            return;
        }
        if (s_fw_size == 0U || s_fw_size > APP_FW_BUF_MAX)
        {
            program_fail("固件为空或超过64KB", (int)(s_fw_size > APP_FW_BUF_MAX));
            return;
        }
        printf("[PROG] 固件大小=%lu字节\r\n", (unsigned long)s_fw_size);

        /* 分块把整份固件读进 RAM（F407 RAM 充裕，先图稳妥；后续可改流式） */
        for (offset = 0U; offset < s_fw_size; offset += DRV_FW_CHUNK_SIZE)
        {
            uint32_t want = (s_fw_size - offset) < DRV_FW_CHUNK_SIZE ?
                            (s_fw_size - offset) : DRV_FW_CHUNK_SIZE;
            if (drv_firmware_read(offset, s_fw_buf + offset, want, &got) != DRV_FW_OK || got != want)
            {
                program_fail("读固件失败", 0);
                return;
            }
        }
        s_state = ST_CONNECT;
        return;
    }

    /* ---------- 连接目标：SWD 握手 + 匹配 Flash 算法 ---------- */
    if (s_state == ST_CONNECT)
    {
        drv_swd_status_t swd_st;
        uint32_t device_id;
        uint32_t flash_kib;
        uint8_t first_ack;
        uint8_t abort_ack;
        uint8_t retry_ack;
        uint8_t phase;
        uint8_t phase_acks[3];
        uint8_t power_ack;
        uint8_t power_status;
        uint32_t ctrlstat;
        uint32_t power_echo;
        uint8_t parity_echo;

        drv_swd_init();
        swd_st = drv_swd_connect(&idcode);
        if (swd_st != DRV_SWD_OK)
        {
            drv_swd_connect_acks(&first_ack, &abort_ack, &retry_ack);
            printf("[PROG] SWD ACK=0x%X IO-test=0x%X stage=%u\r\n",
                   (unsigned int)drv_swd_last_ack(),
                   (unsigned int)drv_swd_line_test(),
                   (unsigned int)drv_swd_fail_stage());
            printf("[PROG] SWD id/abort/power=%X/%X/%X\r\n",
                   (unsigned int)first_ack,
                   (unsigned int)abort_ack,
                   (unsigned int)retry_ack);
            for (phase = 0U; phase < 1U; phase++)
            {
                drv_swd_phase_acks(phase, phase_acks);
                printf("[PROG] phase%u id/abort/power=%X/%X/%X\r\n",
                       (unsigned int)phase,
                       (unsigned int)phase_acks[0],
                       (unsigned int)phase_acks[1],
                       (unsigned int)phase_acks[2]);
                drv_swd_phase_power(phase, &power_ack, &power_status,
                                     &ctrlstat);
                printf("[PROG] phase%u CTRLSTAT ack=%X st=%u val=%08lX\r\n",
                       (unsigned int)phase, (unsigned int)power_ack,
                       (unsigned int)power_status, (unsigned long)ctrlstat);
                drv_swd_phase_echo(phase, &power_echo, &parity_echo);
                printf("[PROG] phase%u power-echo=%08lX parity=%u\r\n",
                       (unsigned int)phase,
                       (unsigned long)power_echo,
                       (unsigned int)parity_echo);
            }
            program_fail("SWD连接失败", (int)swd_st);
            return;
        }
        printf("[PROG] IDCODE=0x%08lX\r\n", (unsigned long)idcode);

        s_algo = drv_flash_find_algo(idcode);
        if (s_algo == (const drv_flash_algo_t *)0)
        {
            program_fail("无匹配的Flash算法", 0);
            return;
        }
        swd_st = drv_swd_read_mem32(APP_F103_DBGMCU_IDCODE, &device_id);
        if (swd_st != DRV_SWD_OK)
        {
            printf("[PROG] SWD stage=%u ACK=0x%X\r\n",
                   (unsigned int)drv_swd_fail_stage(),
                   (unsigned int)drv_swd_last_ack());
            program_fail("读取目标器件ID失败", (int)swd_st);
            return;
        }
        printf("[PROG] DBGMCU_IDCODE=0x%08lX\r\n",
               (unsigned long)device_id);
        if ((device_id & APP_DEVICE_ID_MASK) != APP_F103_DEVICE_ID)
        {
            program_fail("目标不是STM32F103中容量型号", 0);
            return;
        }
        s_target_device_id = device_id;
        swd_st = drv_swd_read_mem32(APP_F103_FLASH_SIZE, &flash_kib);
        if (swd_st != DRV_SWD_OK)
        {
            program_fail("读取目标Flash容量失败", (int)swd_st);
            return;
        }
        flash_kib &= 0xFFFFUL;
        printf("[PROG] Flash容量=%lu KiB\r\n",
               (unsigned long)flash_kib);
        if ((flash_kib == 0U) || (flash_kib > 128U) ||
            (s_fw_size > flash_kib * 1024U))
        {
            program_fail("固件超过目标Flash容量或容量无效", 0);
            return;
        }
        s_target_flash_kib = flash_kib;
        printf("[PROG] 开始烧录（算法=%s）\r\n", s_algo->name);
        s_state = ST_PROGRAM;
        return;
    }

    /* ---------- 烧录：擦 + 写 + 校验 ---------- */
    if (s_state == ST_PROGRAM)
    {
        drv_swd_status_t swd_st;
        uint32_t started_ms;

        /* 固件已在 RAM，先关文件解锁，让 USB 恢复可用 */
        drv_firmware_close();
        drv_sdcard_unlock();

        swd_st = select_program_clock();
        if (swd_st != DRV_SWD_OK)
        {
            program_fail("目标重新校验失败", (int)swd_st);
            return;
        }
        started_ms = HAL_GetTick();
        if (s_algo != (const drv_flash_algo_t *)0)
        {
            swd_st = drv_flash_program(s_algo, s_fw_buf, s_fw_size);
            if ((s_using_10mhz != 0U) &&
                (swd_transport_failed(swd_st) != 0U))
            {
                swd_st = retry_program_at_5mhz();
            }
            if ((s_using_5mhz != 0U) &&
                (swd_transport_failed(swd_st) != 0U))
            {
                swd_st = retry_program_at_2mhz();
            }
            if ((s_using_2mhz != 0U) &&
                (swd_transport_failed(swd_st) != 0U))
            {
                swd_st = retry_program_at_1mhz();
            }
        }
        else
        {
            swd_st = DRV_SWD_ERR_NOTINIT;
        }
        drv_swd_set_slow_clock();
        printf("[PROG] 擦写校验耗时=%lu ms\r\n",
               (unsigned long)(HAL_GetTick() - started_ms));

        if (swd_st == DRV_SWD_OK)
        {
            printf("[PROG] 烧录成功\r\n");
            bsp_led_set_mode(BSP_LED_ON);
            s_state = ST_SUCCESS;
        }
        else
        {
            printf("[PROG] Flash stage=%u SWD stage=%u ACK=0x%X\r\n",
                   (unsigned int)drv_flash_last_stage(),
                   (unsigned int)drv_swd_fail_stage(),
                   (unsigned int)drv_swd_last_ack());
            program_fail("烧录失败", (int)swd_st);
        }
        s_result_delay = 300U;
        return;
    }
}
