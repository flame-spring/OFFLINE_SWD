cmake_minimum_required(VERSION 3.20)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME OFFLINE_SWD)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # ===== 分层架构源码（严格四层：App -> BSP/Driver -> HAL）=====
    # 目录规则：按模块分目录，每个模块的 .c 与 .h 放在同一个文件夹里
    # HAL 层
    ${CMAKE_SOURCE_DIR}/HAL/hal_delay/hal_delay.c
    ${CMAKE_SOURCE_DIR}/HAL/hal_swd/hal_swd.c
    # Driver 层
    ${CMAKE_SOURCE_DIR}/Driver/drv_swd_protocol/drv_swd_protocol.c
    ${CMAKE_SOURCE_DIR}/Driver/drv_flash_algo/drv_flash_algo.c
    ${CMAKE_SOURCE_DIR}/Driver/drv_sdcard/drv_sdcard.c
    ${CMAKE_SOURCE_DIR}/Driver/drv_usbmsc/drv_usbmsc.c
    ${CMAKE_SOURCE_DIR}/Driver/drv_firmware/drv_firmware.c
    ${CMAKE_SOURCE_DIR}/Driver/drv_debug/drv_debug.c
    # BSP 层
    ${CMAKE_SOURCE_DIR}/BSP/bsp_board/bsp_board.c
    ${CMAKE_SOURCE_DIR}/BSP/bsp_led/bsp_led.c
    ${CMAKE_SOURCE_DIR}/BSP/bsp_key/bsp_key.c
    # App 层
    ${CMAKE_SOURCE_DIR}/App/app_scheduler/app_scheduler.c
    ${CMAKE_SOURCE_DIR}/App/app_program/app_program.c
    ${CMAKE_SOURCE_DIR}/App/app_main/app_main.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # ===== 分层架构头文件路径 =====
    # 每个模块目录独立加入搜索路径，因此源码中的 #include "xxx.h" 写法保持不变。
    # 分层约束靠代码评审保证：下层不得引用上层头文件，详见架构报告。
    # HAL 层
    ${CMAKE_SOURCE_DIR}/HAL/hal_delay
    ${CMAKE_SOURCE_DIR}/HAL/hal_swd
    # Driver 层
    ${CMAKE_SOURCE_DIR}/Driver/drv_swd_protocol
    ${CMAKE_SOURCE_DIR}/Driver/drv_flash_algo
    ${CMAKE_SOURCE_DIR}/Driver/drv_sdcard
    ${CMAKE_SOURCE_DIR}/Driver/drv_usbmsc
    ${CMAKE_SOURCE_DIR}/Driver/drv_firmware
    ${CMAKE_SOURCE_DIR}/Driver/drv_debug
    # BSP 层
    ${CMAKE_SOURCE_DIR}/BSP/bsp_board
    ${CMAKE_SOURCE_DIR}/BSP/bsp_led
    ${CMAKE_SOURCE_DIR}/BSP/bsp_key
    # App 层
    ${CMAKE_SOURCE_DIR}/App/app_scheduler
    ${CMAKE_SOURCE_DIR}/App/app_program
    ${CMAKE_SOURCE_DIR}/App/app_main
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
