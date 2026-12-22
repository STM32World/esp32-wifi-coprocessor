/**
 * @file main.c
 * @brief RP2350 host for an ESP32-C3 running ESP-AT over SPI
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * Port of the sl_mcu_stm32f407_at example to the Streamline MCU RP2350 blade.
 * The ESP32-C3 runs ESP-AT (TCP/IP on the ESP); the RP2350 talks AT commands
 * to it over SPI (slave HD protocol, mode 0). No RTOS: a superloop driven by
 * a 1 ms tick, with the SPI transfers running from interrupts.
 *
 * Services: Wi-Fi station on SSID WIFI_SSID (wifi_secrets.h), an HTTP status
 * page on port 80 (plus the /bench endpoints) and the time from
 * time.nist.gov:13 every 10 minutes.
 */

#include <stdint.h>
#include <stdio.h>

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/timer.h"
#include "pico/stdlib.h"

#include "main.h"
#include "wifi_port_rp2350.h"

#include "at_client.h"
#include "at_spi.h"
#include "daytime.h"
#include "http_server.h"
#include "wifi_at.h"
#include "wifi_secrets.h"

#define LED_DELAY 500     // 500 ms
#define STATUS_DELAY 30000 // status line every 30 s

// Volatile variable to mimic STM32's uwTick
volatile uint32_t systick = 0;

// The SPI link to the ESP (see main.h for the pins)
static const wifi_port_rp2350_cfg_t esp_link = {
    .spi = ESP_SPI,
    .baud = ESP_SPI_BAUD,
    .cpol = 0, // SPI mode 0
    .cpha = 0,
    .pin_sck = PIN_ESP_SCK,
    .pin_mosi = PIN_ESP_MOSI,
    .pin_miso = PIN_ESP_MISO,
    .pin_cs = PIN_ESP_CS,
    .pin_hs = PIN_ESP_HS,
    .pin_dr = -1,  // ESP-AT has no data ready line
    .pin_en = PIN_ESP_EN,
    .name = BOARD_ID, // DHCP hostname rp2350-<id>
    .tick = &systick, // the library's milliseconds
};

/**
 * @brief Callback for the repeating timer.
 * @details Works on both ARM and RISC-V.
 */
bool on_timer_tick(struct repeating_timer *t) {
    (void)t;
    systick++;
    return true; // Keep the timer running
}

/**
 * @brief Universal tick initialization using the SDK timer pool.
 */
void universal_tick_init(void) {
    static struct repeating_timer timer;
    // Negative delay means "measure from the start of the last callback"
    // to avoid jitter. -1ms = 1000us frequency.
    add_repeating_timer_ms(-1, on_timer_tick, NULL, &timer);
}

// Perform initialisation
int pico_led_init(void) {
    gpio_init(PICO_DEFAULT_LED_PIN);              // The LED pin is defined in the board header as PICO_DEFAULT_LED_PIN
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT); // Set the LED pin as an output
    return PICO_OK;
}

/**
 * @brief Toggles the state of the default LED.
 */
void pico_toggle_led(void) {
    gpio_xor_mask64(((uint64_t)1 << PICO_DEFAULT_LED_PIN));
}

/**
 * @brief Main entry point.
 */
int main(void) {

    int rc = pico_led_init(); // Initialize the LED GPIO

    hard_assert(rc == PICO_OK); // Ensure LED initialization was successful

    stdio_init_all(); // Initialize all standard I/O (UART0 on GPIO0/1)

    uart_set_baudrate(uart0, 921600); // Same console speed as the STM32 examples

    // Give UART a moment to stabilize
    sleep_ms(50);

    printf("\n\n\nStarting Wi-Fi (ESP-AT) on " BOARD_NAME " at %lu MHz\n", frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_SYS) / 1000);

    // Start the 1 ms tick
    universal_tick_init();

    // The platform port first: the library asks it for the hostname prefix
    // and unique ID during its own init. Sets up the pins and the SPI only.
    wifi_port_rp2350_init(&esp_link);

    // Wi-Fi first (it registers the AT callbacks), then the transport, whose
    // init resets the ESP through EN. Credentials: wifi_secrets.h.
    wifi_at_init(WIFI_SSID, WIFI_PASSWORD, HTTP_SERVER_PORT, &http_server_handler);
    at_spi_init();

    // The superloop. Nothing here blocks for long: every module keeps its own
    // state and does a little work per call. The SPI transfers themselves
    // run from interrupts (at_spi.c); the main loop parses what they bring
    // in and runs the services.
    //  - The LED blinks at 1 Hz: the loop is alive.
    //  - Tick N ( loop = M ) every second.
    //  - A status line every 30 s on the console.
    uint32_t now, loop_cnt = 0, next_blink = LED_DELAY, next_tick = 1000, next_status = STATUS_DELAY;

    while (true) {

        now = systick;

        if (now >= next_blink) {
            pico_toggle_led();
            next_blink = now + LED_DELAY;
        }

        if (now >= next_tick) {
            printf("Tick %lu ( loop = %lu )\n", now / 1000, loop_cnt);
            loop_cnt = 0;
            next_tick = now + 1000;
        }

        ++loop_cnt;

        if (now >= next_status) {
            const at_spi_stats_t *st = at_spi_get_stats();
            printf(
                "status: up %lu s, %s ip %s, state %d, spi xfer %lu tx %lu rx %lu, errors seq %lu len %lu spi %lu ovf %lu, stale %lu\n",
                now / 1000,
                wifi_at_get_hostname(),
                wifi_at_get_ip(),
                wifi_at_get_state(),
                st->transactions,
                st->tx_bytes,
                st->rx_bytes,
                st->seq_errors,
                st->len_errors,
                st->spi_errors,
                st->rx_overflows,
                st->stale_status);
            next_status = now + STATUS_DELAY;
        }

        at_spi_poll();      // safety net; the SPI transfers run from interrupts
        at_client_poll();   // AT lines and socket data from the ESP
        wifi_at_poll();     // Wi-Fi join, server, liveness
        http_server_poll(); // replies to requests that have come in
        daytime_poll();     // NIST time every 10 minutes
    }
}

// vim: ts=4 et nowrap
