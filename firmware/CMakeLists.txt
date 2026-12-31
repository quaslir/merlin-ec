# SPDX-License-Identifier: MIT
#
# merlin-ec firmware for NUCLEO-F303RE on Kestrel RTOS.
#
#   cmake -S firmware -B build/firmware -G Ninja
#   cmake --build build/firmware                   # merlin_ec.elf / .bin / .hex
#   cmake --build build/firmware --target flash    # program via OpenOCD
#   cmake --build build/firmware --target debug    # GDB attached through OpenOCD
#
# See docs/architecture.md ("Firmware dependencies") for why Kestrel is pulled
# with FetchContent and pinned to a full commit SHA.

cmake_minimum_required(VERSION 3.20)

if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi-cortex-m4f.cmake)
endif()

project(merlin_ec_firmware
    VERSION 0.0.1
    DESCRIPTION "merlin-ec embedded controller firmware"
    LANGUAGES C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_C_FLAGS_DEBUG      "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE    "-O2 -g")
set(CMAKE_C_FLAGS_MINSIZEREL "-Os -g")

# ---------------------------------------------------------------------------
# Board files written in this repository (not taken from Kestrel).
# Kestrel's kestrel_add_firmware() reads these two cache variables; setting
# them before Kestrel is fetched makes Kestrel's own defaults a no-op.
#
# app/ layout:
#   board/    startup, linker script, board pin map
#   drivers/  on-chip peripherals (UART, ADC, ...)
#   system/   chip state (reset cause, boot id)
#   proto/    frame handling and command handlers
# ---------------------------------------------------------------------------
set(MERLIN_APP_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/app)
set(MERLIN_PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/protocol)

set(KESTREL_STARTUP_SOURCE ${MERLIN_APP_DIR}/board/startup_stm32f303re.c
    CACHE FILEPATH "Startup file (vector table, Reset_Handler)" FORCE)
set(KESTREL_LINKER_SCRIPT  ${MERLIN_APP_DIR}/board/stm32f303re.ld
    CACHE FILEPATH "Linker script" FORCE)

# SPI3-master loopback selftest: plays the Pi against SPI2 on the same board.
# Needs the jumpers from app/selftest/spi_master_test.c; never for the Pi.
option(SPI_SELFTEST "Build the SPI3-master loopback selftest" OFF)

set(MERLIN_APP_SOURCES
    ${MERLIN_APP_DIR}/main.c
    # drivers
    ${MERLIN_APP_DIR}/drivers/uart_rx.c
    ${MERLIN_APP_DIR}/drivers/adc.c
    ${MERLIN_APP_DIR}/drivers/spi_slave.c
    # system
    ${MERLIN_APP_DIR}/system/reset_cause.c
    ${MERLIN_APP_DIR}/system/boot_id.c
    ${MERLIN_APP_DIR}/system/link_state.c
    ${MERLIN_APP_DIR}/system/events.c
    ${MERLIN_APP_DIR}/system/gpio_lines.c
    ${MERLIN_APP_DIR}/system/exti.c
    # proto
    ${MERLIN_APP_DIR}/proto/proto_task.c
    ${MERLIN_APP_DIR}/proto/dispatch.c
    ${MERLIN_APP_DIR}/proto/cmd_core.c
    ${MERLIN_APP_DIR}/proto/cmd_irq.c
    ${MERLIN_APP_DIR}/proto/cmd_gpio.c
    # Protocol core: same sources as the host tests (firmware/tests).
    ${MERLIN_PROTO_DIR}/src/crc32.c
    ${MERLIN_PROTO_DIR}/src/frame.c
    ${MERLIN_PROTO_DIR}/src/cobs.c
)

if(SPI_SELFTEST)
    list(APPEND MERLIN_APP_SOURCES ${MERLIN_APP_DIR}/selftest/spi_master_test.c)
endif()

set(MERLIN_OPENOCD_ARGS "-f;board/st_nucleo_f3.cfg"
    CACHE STRING "OpenOCD arguments for the flash and debug targets")
set(KESTREL_OPENOCD_ARGS "${MERLIN_OPENOCD_ARGS}" CACHE STRING "" FORCE)

# Fail early with a readable message while the stub code does not exist yet.
set(_missing "")
foreach(_f IN LISTS MERLIN_APP_SOURCES KESTREL_STARTUP_SOURCE KESTREL_LINKER_SCRIPT)
    if(NOT EXISTS ${_f})
        list(APPEND _missing ${_f})
    endif()
endforeach()
if(_missing)
    list(JOIN _missing "\n  " _missing_txt)
    message(FATAL_ERROR
        "merlin-ec firmware sources are missing:\n  ${_missing_txt}\n"
        "See docs/architecture.md, section \"Firmware stub\".")
endif()

# ---------------------------------------------------------------------------
# Kestrel RTOS, pinned to a full commit SHA (tag in the comment).
# Bump in a dedicated commit: "firmware: bump Kestrel to vX.Y.Z".
# Local Kestrel checkout: -DFETCHCONTENT_SOURCE_DIR_KESTREL=/path/to/Kestrel-RTOS
# ---------------------------------------------------------------------------
include(FetchContent)

set(KESTREL_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)
set(KESTREL_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(kestrel
    GIT_REPOSITORY https://github.com/quaslir/Kestrel-RTOS.git
    GIT_TAG        a718887b69c51099a598582746758f1e033a08fa   # v1.0
    GIT_SHALLOW    FALSE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(kestrel)

# ---------------------------------------------------------------------------
# Application image: merlin_ec.elf (+ .bin, .hex, .map, size report)
# ---------------------------------------------------------------------------
kestrel_add_firmware(merlin_ec ${MERLIN_APP_SOURCES})
target_include_directories(merlin_ec PRIVATE
    ${MERLIN_APP_DIR}
    ${MERLIN_APP_DIR}/board
    ${MERLIN_APP_DIR}/drivers
    ${MERLIN_APP_DIR}/system
    ${MERLIN_APP_DIR}/proto
    ${MERLIN_PROTO_DIR}/include)

# ---------------------------------------------------------------------------
# Firmware version (from project()) and build id (git describe), reported by
# GET_VERSION. git describe runs at configure time: reconfigure to refresh.
# ---------------------------------------------------------------------------
find_package(Git QUIET)
set(MERLIN_BUILD_ID "unknown")
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --always --dirty
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE _git_describe
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE _git_result)
    if(_git_result EQUAL 0 AND _git_describe)
        set(MERLIN_BUILD_ID "${_git_describe}")
    endif()
endif()

target_compile_definitions(merlin_ec PRIVATE
    FW_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    FW_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    FW_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    FW_BUILD_ID="${MERLIN_BUILD_ID}")

if(SPI_SELFTEST)
    target_compile_definitions(merlin_ec PRIVATE MERLIN_SPI_SELFTEST=1)
endif()

# ---------------------------------------------------------------------------
# flash / debug
# ---------------------------------------------------------------------------
find_program(OPENOCD_EXECUTABLE openocd)
find_program(MERLIN_GDB arm-none-eabi-gdb)

add_custom_target(flash
    COMMAND ${OPENOCD_EXECUTABLE} ${MERLIN_OPENOCD_ARGS}
            -c "program $<TARGET_FILE:merlin_ec> verify reset exit"
    DEPENDS merlin_ec
    USES_TERMINAL
    VERBATIM
    COMMENT "Flashing merlin_ec.elf with OpenOCD")

# GDB starts OpenOCD itself over a pipe, so no separate OpenOCD process is left
# running. The image is loaded and the core halted at reset.
list(JOIN MERLIN_OPENOCD_ARGS " " _openocd_args_txt)
add_custom_target(debug
    COMMAND ${MERLIN_GDB} $<TARGET_FILE:merlin_ec>
            -ex "target extended-remote | ${OPENOCD_EXECUTABLE} -c \"gdb_port pipe; log_output ${CMAKE_BINARY_DIR}/openocd.log\" ${_openocd_args_txt}"
            -ex "monitor reset halt"
            -ex "load"
            -ex "monitor reset halt"
    DEPENDS merlin_ec
    USES_TERMINAL
    VERBATIM
    COMMENT "Debugging merlin_ec.elf (OpenOCD log: ${CMAKE_BINARY_DIR}/openocd.log)")

message(STATUS "merlin-ec firmware ${PROJECT_VERSION} (${MERLIN_BUILD_ID}, ${CMAKE_BUILD_TYPE}), Kestrel v1.0 @ a718887, SPI selftest ${SPI_SELFTEST}")
