cmake_minimum_required(VERSION 3.22)

#
# 本文件由 STM32CubeMX 生成一次，之后由用户维护（regenerate 不会覆盖）。
# 已加入：app / hardware 用户源码、GBK 编码支持、hex 生成、flash/monitor target。
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

set(CMAKE_PROJECT_NAME text1)
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)   # 供 clangd / nvim LSP 使用

project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

enable_language(C ASM)
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources (HAL/CMSIS + Core)
add_subdirectory(cmake/stm32cubemx)

# ------------------------------------------------------------------------------
# 用户源码：app 层 + hardware 驱动层（与 MDK-ARM 工程一致）
# ------------------------------------------------------------------------------
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    app/smart_meter.c
    app/meter_switch.c
    app/meter_rx.c
    app/meter_ui.c
    app/meter_ui_lvgl.c
    app/ui/ui.c
    app/ui/ui_styles.c
    app/ui/ui_navigator.c
    app/font/lv_font_cn16.c
    app/font/lv_img_lightning.c
    app/meter_alarm.c
    app/meter_limit.c
    app/sound.c
    app/lora_report.c
    hardware/Button/Button.c
    hardware/LED/LED.c
    hardware/Beeper/Beeper.c
    hardware/OLED/OLED.c
    hardware/OLED/OLED_Data.c
    hardware/OLED/lv_port_disp.c
    hardware/Serial/serial.c
    hardware/LoRa/Lora.c
    hardware/Watchdog/Watchdog.c
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    app
    app/font
    app/ui
    third_party/lvgl
    hardware
    hardware/OLED
    hardware/Serial
    hardware/Button
    hardware/LED
    hardware/Beeper
    hardware/LoRa
    hardware/Watchdog
)

# ------------------------------------------------------------------------------
# LVGL 8.3（1bpp 单色）：作为独立静态库编译（不带 GBK 强制字符集），
# 只在用到的模块上消耗 Flash（-ffunction-sections + --gc-sections）
# ------------------------------------------------------------------------------
file(GLOB_RECURSE LVGL_SOURCES CONFIGURE_DEPENDS third_party/lvgl/src/*.c)
add_library(lvgl STATIC ${LVGL_SOURCES})
target_include_directories(lvgl PUBLIC third_party/lvgl)
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)
target_compile_options(lvgl PRIVATE -Os -w)

# ------------------------------------------------------------------------------
# GBK 编码支持：源码含 GBK 中文，必须显式声明，保证中文字节原样写入固件
# ------------------------------------------------------------------------------
target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE
    -finput-charset=GBK
    -fexec-charset=GBK
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    lvgl
)

# ------------------------------------------------------------------------------
# 生成 hex/bin + 显示 size
# ------------------------------------------------------------------------------
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
            "${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex"
    COMMAND ${CMAKE_OBJCOPY} -O binary "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
            "${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin"
    COMMAND ${CMAKE_SIZE} "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
    COMMENT "Generating ${CMAKE_PROJECT_NAME}.hex / .bin"
    VERBATIM
)

# ------------------------------------------------------------------------------
# 命令行烧录 / 串口监视 target（脱离 IDE 的关键）
# ------------------------------------------------------------------------------
set(OPENOCD "C:/OpenOCD-20240916-0.12.0/bin/openocd.exe")
set(OOC_SCRIPTS "C:/OpenOCD-20240916-0.12.0/share/openocd/scripts")
set(FLASH_CFG
    -f "${OOC_SCRIPTS}/interface/stlink.cfg"
    -f "${OOC_SCRIPTS}/target/stm32f1x.cfg")
set(SERIAL_PORT "COM3" CACHE STRING "Serial port used by monitor target")

# OpenOCD 自带的 telnet 串口桥不可靠，监视用 pyocd/putty 等外部工具更稳
find_program(PYOCD_EXE pyocd)

add_custom_target(flash
    COMMAND ${OPENOCD} ${FLASH_CFG}
            -c "program ${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex verify reset exit"
    DEPENDS ${CMAKE_PROJECT_NAME}
    COMMENT "Flash via ST-Link V2 (OpenOCD)"
    VERBATIM
)

add_custom_target(erase
    COMMAND ${OPENOCD} ${FLASH_CFG}
            -c "init" -c "halt" -c "flash erase_sector 0 0 last" -c "reset" -c "exit"
    COMMENT "Erase STM32 flash via ST-Link V2 (OpenOCD)"
    VERBATIM
)

if(PYOCD_EXE)
    add_custom_target(monitor
        COMMAND ${PYOCD_EXE} serial --port ${SERIAL_PORT} --baudrate 115200
        COMMENT "Serial monitor ${SERIAL_PORT} @ 115200"
        VERBATIM
    )
else()
    add_custom_target(monitor
        COMMAND ${CMAKE_COMMAND} -E echo
                "pyocd not found. Use a serial terminal at 115200 8N1."
        VERBATIM
    )
endif()
