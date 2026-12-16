/**
 * @file main.h
 * @brief Pins, SPI port and the 1 ms tick shared by all modules
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 *
 * Streamline MCU RP2354 blade. The ESP32-C3 sits on the same backplane
 * signals the STM32F407 blade uses (F407 pin names in brackets):
 *
 *   SPI1 SCK   GPIO42 (PA5)   -> C3 GPIO6
 *   SPI1 MOSI  GPIO43 (PA7)   -> C3 GPIO7
 *   SPI1 MISO  GPIO40 (PA6)   <- C3 GPIO2
 *   CS         GPIO27 (PA4)   -> C3 GPIO10 (software chip select)
 *   HS         GPIO10 (PC4)   <- C3 GPIO3  (handshake)
 *   DR         GPIO11 (PC5)   <- C3 GPIO4  (data ready, ESP-Hosted only)
 *   EN         GPIO45 (PA3)   -> C3 EN     (open drain, active low)
 *   UART0      GPIO0/1 (PA9/PA10), 921600 baud, printf
 */

#ifndef MAIN_H_
#define MAIN_H_

#include <stdint.h>

#include "pico/stdlib.h"

// The board (PICO_BOARD, see CMakeLists.txt): its name for the console, the
// status page and the DHCP hostname prefix. Both blades use the same pins.
#if defined(SL_MCU_RP2350)
#define BOARD_NAME "RP2350"   // Streamline MCU RP2350 (RP2350B, external flash)
#define BOARD_ID "rp2350"
#else
#define BOARD_NAME "RP2354"   // Streamline MCU RP2354 (RP2354B, flash in package)
#define BOARD_ID "rp2354"
#endif

#define ESP_SPI spi1
#define ESP_SPI_BAUD (10 * 1000 * 1000) // SPI mode 3 (ESP-Hosted full duplex)

#define PIN_ESP_SCK 42
#define PIN_ESP_MOSI 43
#define PIN_ESP_MISO 40
#define PIN_ESP_CS 27
#define PIN_ESP_HS 10
#define PIN_ESP_DR 11
#define PIN_ESP_EN 45

// Volatile variable to mimic STM32's uwTick, counted by a 1 ms repeating timer (main.c)
extern volatile uint32_t systick;

// Milliseconds since the tick started (wraps after 49 days, like HAL_GetTick)
static inline uint32_t get_tick(void) {
    return systick;
}

#endif // MAIN_H_
