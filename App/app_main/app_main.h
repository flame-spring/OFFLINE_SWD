/* ============================================================================
 * @file    app_main.h
 * @brief   App 层 - 应用总入口接口
 * @note    main.c 只需包含本头文件并调用 app_main()，实现 main 与业务解耦。
 * ========================================================================== */
#ifndef __APP_MAIN_H
#define __APP_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  应用入口：初始化所有层、注册任务、启动调度（不返回）
 */
void app_main(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_MAIN_H */
