# SPDX-License-Identifier: MIT
# Host unit tests for the protocol layer (no STM32, no Kestrel).
#   cmake -S firmware/tests -B build/tests -G Ninja
#   cmake --build build/tests && ctest --test-dir build/tests --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(merlin_ec_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG        v2.6.0)
FetchContent_MakeAvailable(unity)

set(PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../protocol)

enable_testing()

function(merlin_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE ${PROTO_DIR}/include)
    target_compile_options(${name} PRIVATE
        -Wall -Wextra -Wshadow -Wundef -Werror
        -O0 -g -fno-omit-frame-pointer
        -fsanitize=address,undefined)
    target_link_options(${name} PRIVATE -fsanitize=address,undefined)
    target_link_libraries(${name} PRIVATE unity)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

merlin_add_test(test_crc32 test_crc32.c ${PROTO_DIR}/src/crc32.c)
