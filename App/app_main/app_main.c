/* ============================================================================
 * @file    app_main.c
 * @brief   App 层 - 应用总入口实现
 * @note    职责：初始化各层 -> 注册周期任务 -> 启动调度器。
 *          任务清单（协作式，周期各异，互不抢占）：
 *            - LED 灯语刷新：1ms
 *            - 按键扫描：10ms
 *            - 烧录状态机：10ms
 * ========================================================================== */
#include "app_main.h"
#include "app_scheduler.h"
#include "app_program.h"
#include "bsp_board.h"
#include "bsp_led.h"
#include "bsp_key.h"
#include "drv_sdcard.h"
#include "drv_debug.h"
#include "drv_firmware.h"
#include "drv_usbmsc.h"
#include "usb_device.h"
#include "stdio.h"

/* 按键扫描任务：10ms 周期，把事件转发给烧录状态机 */
static void task_key(void)
{
    bsp_key_event_t evt = bsp_key_scan();
    if (evt == BSP_KEY_SHORT)
    {
        app_program_on_key(1U);   /* 短按 -> 启动烧录 */
    }
    else if (evt == BSP_KEY_LONG)
    {
        printf("[APP] 长按：在线DAP模式预留\r\n");
    }
}

/* LED 刷新任务：1ms 周期，非阻塞闪烁 */
static void task_led(void)
{
    bsp_led_refresh();
}

/* 烧录状态机任务：10ms 周期 */
static void task_program(void)
{
    app_program_task();
}

/* USB callbacks only record counters; diagnostics are printed outside IRQ. */
static void task_usb_diag(void)
{
    static uint8_t last_state = 0xFFU;
    static uint32_t last_read_failures = 0U;
    static uint8_t saw_capacity = 0U;
    static uint8_t saw_read = 0U;
    static uint8_t saw_lba0 = 0U;
    drv_msc_diag_t diag;
    uint8_t state = hUsbDeviceFS.dev_state;

    drv_msc_get_diag(&diag);
    if ((state == last_state) &&
        (diag.read_failures == last_read_failures) &&
        ((diag.capacity_calls == 0U) || (saw_capacity != 0U)) &&
        ((diag.read_calls == 0U) || (saw_read != 0U)) &&
        ((diag.lba0_reads == 0U) || (saw_lba0 != 0U)))
    {
        return;
    }

    printf("[USB] state=%u cap=%lu/%lu read=%lu/%lu\r\n",
           (unsigned int)state,
           (unsigned long)diag.capacity_calls,
           (unsigned long)diag.capacity_failures,
           (unsigned long)diag.read_calls,
           (unsigned long)diag.read_failures);
    if (diag.read_failures != last_read_failures)
    {
        printf("[USB] last read LBA=%lu status=%u SDerr=0x%08lX\r\n",
               (unsigned long)diag.last_read_lba,
               (unsigned int)diag.last_read_status,
               (unsigned long)diag.last_sd_error);
    }
    if ((diag.lba0_reads != 0U) && (saw_lba0 == 0U))
    {
        printf("[USB] LBA0 signature=0x%04X\r\n",
               (unsigned int)diag.lba0_signature);
    }
    last_state = state;
    last_read_failures = diag.read_failures;
    saw_capacity = (diag.capacity_calls != 0U) ? 1U : 0U;
    saw_read = (diag.read_calls != 0U) ? 1U : 0U;
    saw_lba0 = (diag.lba0_reads != 0U) ? 1U : 0U;
}

void app_main(void)
{
    /* ---- 1) 板级 + 驱动初始化（依赖顺序：BSP -> Driver） ---- */
    bsp_board_init();
    drv_sdcard_init();
    drv_debug_init();
    bsp_led_init();
    bsp_key_init();

    printf("[APP] 系统启动完成，等待按键\r\n");

    /* ---- 2) 先挂载 SD，再允许 USB 主机访问卡 ---- */
    if (drv_firmware_mount() != DRV_FW_OK)
    {
        printf("[APP] 警告：TF卡挂载失败，请检查卡（具体 FRESULT 见上一行）\r\n");
    }

    /* ---- 3) 应用初始化 ---- */
    app_sched_init();
    app_program_init();

    MX_USB_DEVICE_Init();

    /* ---- 4) 注册周期任务 ---- */
    app_sched_register(task_led, 1U);       /* 灯语 1ms */
    app_sched_register(task_key, 10U);      /* 按键 10ms */
    app_sched_register(task_program, 10U);  /* 烧录状态机 10ms */
    app_sched_register(task_usb_diag, 1000U);

    /* ---- 5) 启动调度器（永不返回） ---- */
    app_sched_run();
}
