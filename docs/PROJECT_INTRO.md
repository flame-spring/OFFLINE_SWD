# OFFLINE_SWD 项目介绍

**版本：v1.0.0**  
**作者：flame**  
**更新日期：2026-12-09**

## 1. 项目定位

OFFLINE_SWD 是一款以 STM32F407 为主控的 TF 卡离线烧录器。电脑通过 USB MSC 将 TF 卡当作虚拟 U 盘，用户复制 `FW.BIN` 后，烧录器从卡中读取固件，通过 GPIO 模拟 SWD 为 STM32F103C8T6 目标板烧录。烧录过程包括连接、型号核对、按页擦除、半字写入、完整读回校验，以及成功后的目标复位。

本版本的目标范围按**运行时器件 ID**限定：`DBGMCU_IDCODE` 低 12 位必须为 `0x410`。仅凭芯片外壳丝印或 SWD DP IDCODE 不足以放宽此限制。曾有一块标为 `STM32F103C8T6A` 的板报告 `0x412`，当前版本会在擦除前拒绝它。

## 2. 硬件与引脚

| 资源 | 配置 | 用途 |
| --- | --- | --- |
| 主控 | STM32F407 | FatFs、USB MSC、SWD 软件主机与状态机 |
| TF 卡 | SDIO，4 位数据总线 | 固件文件存储、USB 虚拟 U 盘介质 |
| USB | USB OTG FS，PA11/PA12 | 电脑访问 TF 卡 |
| 目标 SWCLK | PB13 | 接目标芯片 SWCLK |
| 目标 SWDIO | PB14 | 接目标芯片 SWDIO，双向切换 |
| TF 卡检测 | PD3，低电平为插卡 | 判断卡是否在位 |
| 按键 | PA0 | 短按启动烧录 |
| 绿色 LED | PB2 | 待机、烧录、成功和失败灯语 |
| 调试串口 | USART6，PC6/PC7 | 输出初始化、USB 与烧录日志 |

目标板必须获得符合芯片要求的供电，两板必须共地。烧录器仅使用 SWCLK、SWDIO 和 GND 完成当前 SWD 通信；硬件连接的供电方式应按实际板卡设计确认。

## 3. 软件架构

```mermaid
flowchart TD
    Main[Core/main.c：HAL 与系统时钟] --> App[App：启动、调度、烧录状态机]
    App --> BSP[BSP：板级初始化、按键、LED]
    App --> Driver[Driver：固件文件、SD 卡、USB MSC、SWD、Flash]
    Driver --> HAL[HAL：SWD GPIO 时序、DWT 延时]
    BSP --> Cube[STM32 HAL / CubeMX 外设配置]
    Driver --> FatFs[FatFs / SDIO]
    Driver --> USB[USB MSC]
```

`main.c` 只负责 HAL 与系统时钟初始化，然后进入 `app_main()`。BSP 初始化 GPIO、DMA、SDIO、串口与 FatFs 驱动。App 首次挂载 TF 卡后才启动 USB，避免 USB 枚举回调与卡初始化并发。协作式调度器以 `HAL_GetTick()` 为时基：LED 1 ms、按键 10 ms、烧录状态机 10 ms、USB 诊断 1000 ms。

主要模块如下：

| 目录 | 职责 |
| --- | --- |
| `App/app_program` | `IDLE → PREPARE → CONNECT → PROGRAM → SUCCESS/FAILED` 状态机 |
| `App/app_scheduler` | 周期任务调度 |
| `BSP/bsp_board`、`bsp_key`、`bsp_led` | 板级初始化、人机输入输出 |
| `Driver/drv_firmware` | FatFs 挂载和 `FW.BIN` 读取 |
| `Driver/drv_sdcard`、`drv_usbmsc` | SD 块读写、USB MSC 桥接与访问互斥 |
| `Driver/drv_swd_protocol` | SWD 请求、ACK、DP/AP 及目标内存访问 |
| `Driver/drv_flash_algo` | STM32F103 Flash 控制器擦写与校验 |
| `HAL/hal_swd`、`hal_delay` | PB13/PB14 翻转和 DWT 周期延时 |

## 4. 功能与核心算法

### 4.1 TF 卡和虚拟 U 盘

FatFs 使用 SDIO DMA 访问 TF 卡；对 DMA 未对齐缓冲区使用对齐的 scratch buffer。USB MSC 将同一介质按块暴露给电脑。USB 存储回调通过阻塞式 HAL SD 读写访问扇区，SDIO 传输时钟已降至适合该轮询路径的 4 MHz。卡检测脚和 SDIO CMD/数据线启用上拉。电脑复制文件期间应避免触发烧录；启动烧录后先持有 SD 访问锁，读取整份固件到主控 RAM，再释放卡锁并开始 SWD 烧录。

### 4.2 SWD 软件主机

SWCLK 由 PB13 产生，PB14 在输出和输入之间切换。每个 SWD 请求按 LSB first 发送 Start、APnDP、RnW、地址、奇偶位、Stop 和 Park；随后执行 turnaround，采样 3 位 ACK，读写 32 位数据并校验奇偶位。连接流程执行线路复位、JTAG→SWD 切换、DP IDCODE 读取、ABORT 清错、DP SELECT 选 0、调试与系统电源请求及确认。AP 访问通过 SELECT 选 AP/寄存器银行，目标内存读写使用 MEM-AP 的 CSW、TAR、DRW 和 DP RDBUFF。

连接与器件核对使用约 100 kHz 的时序设置档。核对后依次尝试 10、5、2、1 MHz 设置档，每档连续两次读取器件 ID 和 Flash 容量；若失败，重新以低速连接并尝试下一档。高速擦写中发生 SWD 通信错误时，流程按较低档位有限次重试。上述档位是软件延时参数；实际引脚 SWCLK 频率尚未测量。

### 4.3 目标确认与烧录

固件文件上限为 64 KiB。程序检查目标 DP ID 格式、`DBGMCU_IDCODE` 低 12 位 `0x410` 和芯片报告的 Flash 容量；烧录驱动还检查 `FW.BIN` 的初始栈顶和 Thumb 复位向量是否落在 STM32F103C8T6 的配置范围内。即使芯片报告 128 KiB Flash，本版本自有缓冲区与算法配置仍只允许从 `0x08000000` 起的 64 KiB 范围。

烧录驱动通过 MEM-AP 操作 STM32F103 Flash 控制寄存器：暂停目标内核、解锁 Flash、按 1 KiB 页擦除固件覆盖范围、以 16 位半字写入、检查每次写入后的忙位和错误位，最后逐 32 位字读回并与原始固件比较。连续写入阶段只设置一次 `FLASH_CR.PG`，进入该阶段前清除状态位一次。成功后退出编程模式、锁定 Flash 并请求目标复位；错误路径尝试退出编程模式和锁定 Flash，并输出失败阶段。

## 5. v1.0.0 性能

以下为用户串口日志记录，同一 3100 字节 `FW.BIN`、目标报告 Flash 128 KiB；测试不是自动化基准。`擦写校验耗时` 从调用烧录驱动前计时，不包含复制固件文件和按键等待。各阶段的源代码曾逐步优化，不能把表内差异全部归因于 SWCLK 档位。

| 测试阶段 | SWD 设置档 | 3100 字节擦写加校验 | 结果 |
| --- | ---: | ---: | --- |
| 早期基线 | 100 kHz 左右 | 10029 ms | 成功 |
| 调整连接后 | 2 MHz | 5580 ms | 成功 |
| 调整连接后 | 5 MHz | 4470 ms | 成功 |
| 同一阶段 | 10 MHz | 4471 ms | 成功 |
| PG 连续写优化后 | 10 MHz | 2905 ms | 成功 |
| 状态位清除优化后，当前版本 | 10 MHz | **2122 ms** | **成功** |

当前实测相对 4471 ms 的同档早期结果缩短约 53%。10 MHz 是目标延时参数，GPIO 位翻转和函数开销会限制实际频率；没有逻辑分析仪测量值，不应将其写成“实测 10 MHz”。

## 6. 使用步骤

1. 使用 FAT 文件系统的 TF 卡；当前 FatFs 配置不启用 exFAT。将卡插入烧录器，连接电脑 USB，确认虚拟 U 盘可访问。
2. 将为 STM32F103C8T6、从 `0x08000000` 起始的原始二进制文件放在卡根目录，名称必须是 `FW.BIN`。文件需非空且不超过 64 KiB；使用 FatFs 8.3 文件名。
3. 文件复制完成后在电脑上安全弹出虚拟 U 盘。连接目标板 SWCLK、SWDIO、GND，确认目标板供电。
4. 短按并松开 PA0 按键。串口日志依次显示文件大小、DP ID、`DBGMCU_IDCODE`、Flash 容量、所选 SWD 档位、擦写校验耗时和结果。
5. LED 慢闪是待机就绪，快闪是烧录中，急闪是失败，成功后常亮约 3 秒，然后回到慢闪。

长按按键和“在线 DAP 模式”目前仅保留提示，不能视为已实现的功能。USB 连接状态 `state=4` 可能表示挂起，应结合电脑是否在访问设备判断，不应单凭它诊断 SD 或 SWD 故障。

## 7. 构建与边界

工程包含 `OFFLINE_SWD.ioc`、CMake Preset、STM32F4 HAL、CMSIS、FatFs 和 USB Device 源码。配置 ARM GNU 工具链与 Ninja 后，使用 `cmake --preset Debug`、`cmake --build --preset Debug` 构建。当前文档发布未重新编译，性能数字来自用户上板日志。

项目自有代码按根目录 MIT 许可证发布。第三方组件各自的许可证及版权声明保留在相应目录；使用和再分发时应分别遵守。源码仓库不包含本地构建输出和用户固件 `FW.BIN`。
