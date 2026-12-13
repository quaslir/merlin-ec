# SPDX-License-Identifier: MIT
#
# CMake toolchain file: GNU Arm Embedded (arm-none-eabi) for STM32F303RE,
# Cortex-M4 with single-precision FPU, hardware floating-point ABI.

set(CMAKE_SYSTEM_NAME      Generic)   # bare metal, no OS
set(CMAKE_SYSTEM_PROCESSOR arm)

set(MERLIN_TOOLCHAIN_PREFIX arm-none-eabi-)

set(CMAKE_C_COMPILER   ${MERLIN_TOOLCHAIN_PREFIX}gcc)
set(CMAKE_ASM_COMPILER ${MERLIN_TOOLCHAIN_PREFIX}gcc)

find_program(CMAKE_OBJCOPY ${MERLIN_TOOLCHAIN_PREFIX}objcopy REQUIRED)
find_program(CMAKE_SIZE    ${MERLIN_TOOLCHAIN_PREFIX}size    REQUIRED)

# The compiler check would try to link an executable, which fails without a
# linker script: test with a static library instead.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(MERLIN_MCU_FLAGS "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard")

set(CMAKE_C_FLAGS_INIT   "${MERLIN_MCU_FLAGS} -ffunction-sections -fdata-sections -fno-common")
set(CMAKE_ASM_FLAGS_INIT "${MERLIN_MCU_FLAGS} -x assembler-with-cpp")

# newlib-nano, syscall stubs, drop unused sections
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "${MERLIN_MCU_FLAGS} -specs=nano.specs -specs=nosys.specs -Wl,--gc-sections")

# Programs from the host, headers and libraries from the target only
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
