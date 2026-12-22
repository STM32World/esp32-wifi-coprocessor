/**
 * @file wifi_port_rp2350.h
 * @brief pico-sdk port of the Wi-Fi host library (RP2350, also fine for the RP2040)
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * The application fills in a wifi_port_rp2350_cfg_t (SPI instance, clock,
 * mode, pins) and calls wifi_port_rp2350_init() before the library's init.
 *
 * Uses on its own:
 *   the SPI instance given (PL022), two DMA channels (claimed), a shared
 *   handler on DMA_IRQ_0, raw GPIO interrupt handlers on HS and DR (the
 *   application can still use gpio_set_irq_callback for other pins), and
 *   one-shot alarms from the SDK's default alarm pool.
 * The DMA, GPIO and timer interrupts all run at the SDK's default priority,
 * so they never nest (wifi_port.h asks for that).
 *
 * Needs: pico_stdlib, hardware_spi, hardware_dma, pico_unique_id.
 */

#ifndef WIFI_PORT_RP2350_H_
#define WIFI_PORT_RP2350_H_

#include <stdint.h>

#include "hardware/spi.h"

typedef struct {
    spi_inst_t *spi;    // spi0 or spi1
    uint32_t baud;      // requested SPI clock in Hz (the PL022 gets close to it)
    uint8_t cpol;       // SPI mode: ESP-Hosted 3 (1, 1), ESP-AT 0 (0, 0)
    uint8_t cpha;
    int8_t pin_sck;
    int8_t pin_mosi;
    int8_t pin_miso;
    int8_t pin_cs;      // software chip select, push-pull
    int8_t pin_hs;      // handshake from the ESP
    int8_t pin_dr;      // data ready from the ESP (ESP-Hosted), -1 if not used
    int8_t pin_en;      // the ESP's EN, open drain (the ESP board pulls it up)
    const char *name;   // DHCP hostname prefix, e.g. "rp2354"
    volatile uint32_t *tick;    // the application's 1 ms tick (a repeating SDK timer
                                // counting systick, like uwTick on the STM32), read by
                                // wifi_port_millis(); NULL: use the 1 MHz system timer
} wifi_port_rp2350_cfg_t;

// Call once, before the library's init. Sets up the pins and the SPI (CS
// high, EN released, SCK at its idle level). The configuration must stay
// valid (it is kept by reference).
void wifi_port_rp2350_init(const wifi_port_rp2350_cfg_t *cfg);

#endif /* WIFI_PORT_RP2350_H_ */
