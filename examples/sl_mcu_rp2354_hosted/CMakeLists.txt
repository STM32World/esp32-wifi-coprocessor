# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion RISCV_PICO_2_3_1_0)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_PLATFORM rp2350-riscv)   # Hazard3 RISC-V cores (rp2350 for the Arm Cortex-M33)

# custom board headers
set(PICO_BOARD_HEADER_DIRS "${CMAKE_SOURCE_DIR}/boards/include" CACHE STRING "Extra board header dirs")

# sl_mcu_rp2354 (Streamline MCU RP2354) or sl_mcu_rp2350 (Streamline MCU RP2350):
#   cmake -B build -DPICO_BOARD=sl_mcu_rp2350
set(PICO_BOARD sl_mcu_rp2354 CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(main C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# The Wi-Fi host library, shared with the STM32 examples (esplib -> ../../src)
include(${CMAKE_CURRENT_LIST_DIR}/esplib/port/rp2350/esplib.cmake)

add_executable(main
    main.c
    http_server.c
    daytime.c
)

get_filename_component(TOOLCHAIN_BIN_DIR ${CMAKE_C_COMPILER} DIRECTORY)
find_program(CMAKE_SIZE_UTIL NAMES riscv32-pico-elf-size arm-none-eabi-size HINTS ${TOOLCHAIN_BIN_DIR})

add_custom_command(TARGET main POST_BUILD
    COMMAND ${CMAKE_SIZE_UTIL} $<TARGET_FILE:main>
)

# Add specific optimization flags to your 'main' target
target_compile_options(main PRIVATE
    -O2
    -Wall
    -ffunction-sections
    -fdata-sections
)

target_include_directories(main PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

# pull in common dependencies
target_link_libraries(main
    pico_stdlib
    esplib_esp_hosted   # esplib/esp_hosted, esplib/common and the RP2350 port
    hardware_clocks
    pico_lwip       # lwIP bundled with the pico-sdk (raw API, NO_SYS; lwipopts.h here)
    pico_lwip_arch  # the SDK's arch/cc.h (LWIP_RAND from pico_rand)
)

pico_enable_stdio_uart(main 1)
pico_enable_stdio_usb(main 0)

# create map/bin/hex file etc.
pico_add_extra_outputs(main)
