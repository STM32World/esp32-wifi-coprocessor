/**
 * @file sl_mcu_rp2350.h
 * @brief pico-sdk board definition for the Streamline MCU RP2350 blade
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * RP2350B, 16 MB external QSPI flash. Selected with
 * set(PICO_BOARD sl_mcu_rp2350) in CMakeLists.txt, which points
 * PICO_BOARD_HEADER_DIRS at boards/include. Sets the chip variant, flash
 * size, the LED and the default UART and I2C pins; each value can still be
 * overridden from the build.
 */

#ifndef _BOARDS_SL_MCU_RP2350_H
#define _BOARDS_SL_MCU_RP2350_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)

#define SL_MCU_RP2350

// --- RP2350 VARIANT ---
#define PICO_RP2350B 1

#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// Based on schematic: Pin 39 (PC13) -> GPIO 37
#ifndef PICO_DEFAULT_LED_PIN
#define PICO_DEFAULT_LED_PIN 37
#endif

// --- UART ---
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 0
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 1
#endif

// --- I2C 0 (Default I2C) ---
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 0
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 8
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 9
#endif

// --- I2C 1 ---
#ifndef PICO_DEFAULT_I2C1_SDA_PIN
#define PICO_DEFAULT_I2C1_SDA_PIN 2
#endif
#ifndef PICO_DEFAULT_I2C1_SCL_PIN
#define PICO_DEFAULT_I2C1_SCL_PIN 3
#endif

#endif // _BOARDS_SL_MCU_RP2350_H