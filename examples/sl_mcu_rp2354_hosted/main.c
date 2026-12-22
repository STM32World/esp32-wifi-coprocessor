/**
 * @file main.c
 * @brief RP2354 host for an ESP32-C3 running ESP-Hosted over SPI
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * Port of the sl_mcu_stm32f407_hosted example to the Streamline MCU RP2354
 * blade. The ESP32-C3 runs the ESP-Hosted v3 coprocessor firmware: Wi-Fi
 * control over RPC, and plain Ethernet frames that the RP2354 runs through
 * its own lwIP stack (the copy bundled with the pico-sdk, raw API, NO_SYS).
 * SPI full duplex, mode 3, with handshake and data ready lines. No RTOS: a
 * superloop driven by a 1 ms tick, with the SPI transfers running from
 * interrupts.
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

#include "daytime.h"
#include "esp_host.h"
#include "esp_rpc.h"
#include "http_server.h"
#include "wifi_netif.h"
#include "wifi_secrets.h"
#include "wifi_sta.h"

#define LED_DELAY 500     // 500 ms
#define STATUS_DELAY 30000 // status line every 30 s

// Volatile variable to mimic STM32's uwTick
volatile uint32_t systick = 0;

// The SPI link to the ESP (see main.h for the pins)
static const wifi_port_rp2350_cfg_t esp_link = {
    .spi = ESP_SPI,
    .baud = ESP_SPI_BAUD,
    .cpol = 1, // SPI mode 3
    .cpha = 1,
    .pin_sck = PIN_ESP_SCK,
    .pin_mosi = PIN_ESP_MOSI,
    .pin_miso = PIN_ESP_MISO,
    .pin_cs = PIN_ESP_CS,
    .pin_hs = PIN_ESP_HS,
    .pin_dr = PIN_ESP_DR,
    .pin_en = PIN_ESP_EN,
    .name = BOARD_ID, // DHCP hostname rp2354-<id>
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

    printf("\n\n\nStarting Wi-Fi (ESP-Hosted) on " BOARD_NAME " at %lu MHz\n", frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_SYS) / 1000);

    // Start the 1 ms tick
    universal_tick_init();

    // The platform port first: the library asks it for the hostname prefix
    // and unique ID during its own init. Sets up the pins and the SPI only.
    wifi_port_rp2350_init(&esp_link);

    // Order matters: the RPC layer and Wi-Fi state machine first, then lwIP
    // and the web server, then the transport, whose init resets the
    // coprocessor through EN. Credentials: wifi_secrets.h.
    esp_rpc_init(wifi_sta_rpc_event);
    wifi_sta_init(WIFI_SSID, WIFI_PASSWORD);
    wifi_netif_init();
    http_server_init();
    esp_host_init();

    // The superloop. Nothing here blocks for long: every module keeps its own
    // state and does a little work per call. The SPI transfers themselves
    // run from interrupts (esp_spi.c); the main loop hands received frames
    // to RPC and lwIP, and runs the services.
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
            const esp_spi_stats_t *st = esp_spi_get_stats();
            uint32_t ip = wifi_netif_get_ip();
            printf(
                "status: up %lu s, ip %lu.%lu.%lu.%lu, spi xfer %lu tx %lu rx %lu, errors %lu/%lu/%lu\n",
                now / 1000,
                ip & 0xff,
                (ip >> 8) & 0xff,
                (ip >> 16) & 0xff,
                ip >> 24,
                st->transactions,
                st->tx_frames,
                st->rx_frames,
                st->rx_bad_checksum,
                st->rx_bad_header,
                st->spi_errors);
            next_status = now + STATUS_DELAY;
        }

        esp_host_poll();   // received frames to RPC/lwIP; the SPI transfers run from interrupts
        wifi_sta_poll();   // Wi-Fi bring-up over RPC, liveness, RSSI
        wifi_netif_poll(); // lwIP input and timers; the HTTP server runs in its callbacks
        daytime_poll();    // NIST time every 10 minutes
    }
}

// vim: ts=4 et nowrap
