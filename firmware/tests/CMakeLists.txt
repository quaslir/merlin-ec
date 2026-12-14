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

set(MERLIN_TEST_CFLAGS
    -Wall -Wextra -Wshadow -Wundef -Werror
    -O0 -g -fno-omit-frame-pointer
    -fsanitize=address,undefined)

# Protocol layer as a host library, shared by all tests.
add_library(mec_protocol STATIC
    ${PROTO_DIR}/src/crc32.c
    ${PROTO_DIR}/src/frame.c
    ${PROTO_DIR}/src/cobs.c)
target_include_directories(mec_protocol PUBLIC ${PROTO_DIR}/include)
target_compile_options(mec_protocol PRIVATE ${MERLIN_TEST_CFLAGS})
target_link_options(mec_protocol PUBLIC -fsanitize=address,undefined)

enable_testing()

function(merlin_add_test name)
    add_executable(${name} ${ARGN})
    target_compile_options(${name} PRIVATE ${MERLIN_TEST_CFLAGS})
    target_link_libraries(${name} PRIVATE mec_protocol unity)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

merlin_add_test(test_crc32 test_crc32.c)
merlin_add_test(test_frame test_frame.c)
merlin_add_test(test_cobs test_cobs.c)
merlin_add_test(test_bytes test_bytes.c)
