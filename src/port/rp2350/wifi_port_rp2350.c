/**
 * @file wifi_port_rp2350.c
 * @brief pico-sdk port of the Wi-Fi host library
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * See wifi_port.h for the interface and wifi_port_rp2350.h for the set-up.
 *
 * SPI: the PL022 with two DMA channels, TX paced by the SPI TX DREQ and RX
 * by the RX DREQ. The RX channel finishing means the last byte has been
 * clocked, so its interrupt (DMA_IRQ_0) is XFER_DONE. The PL022 has no
 * error the library could act on, so XFER_ERROR is never sent; a transfer
 * that hangs is caught by the library's own timeout.
 *
 * HS and DR: raw GPIO interrupt handlers on rising edges. One-shot timer:
 * an alarm from the SDK's default alarm pool. Milliseconds: the application's
 * 1 ms systick if it gives one (cfg->tick), else the 1 MHz system timer; the
 * fast counter is always the system timer.
 */

#include "wifi_port.h"
#include "wifi_port_rp2350.h"

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "pico/time.h"
#include "pico/unique_id.h"

static const wifi_port_rp2350_cfg_t *cfg;
static wifi_port_event_cb_t event_cb;
static int dma_tx_chan = -1;
static int dma_rx_chan = -1;
static volatile uint8_t timer_armed;

/* --- Time, concurrency, identity ---------------------------------------- */

uint32_t wifi_port_millis(void) {
    if (cfg && cfg->tick) {
        return *cfg->tick;
    }
    return (uint32_t) (time_us_64() / 1000);
}

void wifi_port_delay_ms(uint32_t ms) {
    sleep_ms(ms);
}

uint32_t wifi_port_hires(void) {
    return time_us_32();
}

uint32_t wifi_port_hires_per_us(void) {
    return 1;
}

uint32_t wifi_port_irq_save(void) {
    return save_and_disable_interrupts();
}

void wifi_port_irq_restore(uint32_t state) {
    restore_interrupts(state);
}

// The 64 bit unique board ID (from the flash chip) folded to 32 bits.
uint32_t wifi_port_unique_id(void) {
    pico_unique_board_id_t uid;
    pico_get_unique_board_id(&uid);
    uint32_t id = 0;
    for (int i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; ++i) {
        id = (id << 8 | id >> 24) ^ uid.id[i];
    }
    return id;
}

const char* wifi_port_name(void) {
    return cfg && cfg->name ? cfg->name : "rp2350";
}

/* --- GPIO ------------------------------------------------------------------ */

int wifi_port_hs(void) {
    return gpio_get(cfg->pin_hs);
}

int wifi_port_dr(void) {
    return cfg->pin_dr >= 0 ? gpio_get(cfg->pin_dr) : 0;
}

// An HS edge latched but not handled yet (we're in another handler, or the
// main loop has interrupts off).
int wifi_port_hs_edge_pending(void) {
    return (gpio_get_irq_event_mask(cfg->pin_hs) & GPIO_IRQ_EDGE_RISE) != 0;
}

void wifi_port_cs(int level) {
    gpio_put(cfg->pin_cs, level != 0);
}

// Open drain: released = input (the ESP board pulls EN up), asserted =
// output low (the output latch stays 0).
void wifi_port_en(int level) {
    gpio_set_dir(cfg->pin_en, level ? GPIO_IN : GPIO_OUT);
}

void wifi_port_link_irq_enable(int on) {
    if (on) {
        gpio_acknowledge_irq(cfg->pin_hs, GPIO_IRQ_EDGE_RISE);
    }
    gpio_set_irq_enabled(cfg->pin_hs, GPIO_IRQ_EDGE_RISE, on != 0);
    if (cfg->pin_dr >= 0) {
        if (on) {
            gpio_acknowledge_irq(cfg->pin_dr, GPIO_IRQ_EDGE_RISE);
        }
        gpio_set_irq_enabled(cfg->pin_dr, GPIO_IRQ_EDGE_RISE, on != 0);
    }
}

// IO_IRQ_BANK0 (raw handler for HS and DR): acknowledge, then report.
// Acknowledging first means wifi_port_hs_edge_pending() doesn't take this
// edge for a fresh one.
static void gpio_irq_handler(void) {
    if (gpio_get_irq_event_mask(cfg->pin_hs) & GPIO_IRQ_EDGE_RISE) {
        gpio_acknowledge_irq(cfg->pin_hs, GPIO_IRQ_EDGE_RISE);
        if (event_cb) {
            event_cb(WIFI_PORT_EVT_HS_RISE);
        }
    }
    if (cfg->pin_dr >= 0 && (gpio_get_irq_event_mask(cfg->pin_dr) & GPIO_IRQ_EDGE_RISE)) {
        gpio_acknowledge_irq(cfg->pin_dr, GPIO_IRQ_EDGE_RISE);
        if (event_cb) {
            event_cb(WIFI_PORT_EVT_DR_RISE);
        }
    }
}

/* --- One-shot timer (SDK alarm) ------------------------------------------ */

static int64_t alarm_cb(alarm_id_t id, void *user_data) {
    (void) id;
    (void) user_data;
    timer_armed = 0;
    if (event_cb) {
        event_cb(WIFI_PORT_EVT_TIMER);
    }
    return 0;   // one-shot
}

void wifi_port_timer_start(uint32_t us) {
    if (timer_armed) {
        return;
    }
    timer_armed = 1;
    if (add_alarm_in_us(us ? us : 1, alarm_cb, NULL, true) < 0) {
        timer_armed = 0;    // no alarm slot free; the library's poll retries
    }
}

/* --- SPI with DMA -------------------------------------------------------- */

int wifi_port_spi_xfer(const uint8_t *tx, uint8_t *rx, uint16_t len) {
    if (!len) {
        return -1;
    }
    dma_channel_set_read_addr(dma_tx_chan, tx, false);
    dma_channel_set_trans_count(dma_tx_chan, len, false);
    dma_channel_set_write_addr(dma_rx_chan, rx, false);
    dma_channel_set_trans_count(dma_rx_chan, len, false);
    // Both at once: RX must be ready before the first byte comes back.
    dma_start_channel_mask((1u << dma_tx_chan) | (1u << dma_rx_chan));
    return 0;
}

// Stop both channels (with the RX interrupt masked, so an abort can't raise
// a stray completion) and empty the SPI RX FIFO.
void wifi_port_spi_abort(void) {
    dma_channel_set_irq0_enabled(dma_rx_chan, false);
    dma_channel_abort(dma_tx_chan);
    dma_channel_abort(dma_rx_chan);
    dma_channel_acknowledge_irq0(dma_rx_chan);
    dma_channel_set_irq0_enabled(dma_rx_chan, true);
    while (spi_is_busy(cfg->spi)) {
    }
    while (spi_is_readable(cfg->spi)) {
        (void) spi_get_hw(cfg->spi)->dr;
    }
}

uint32_t wifi_port_spi_hz(void) {
    return spi_get_baudrate(cfg->spi);
}

// DMA_IRQ_0 (shared): the RX channel finished, so the transfer is complete.
static void dma_irq_handler(void) {
    if (!dma_channel_get_irq0_status(dma_rx_chan)) {
        return;
    }
    dma_channel_acknowledge_irq0(dma_rx_chan);
    if (event_cb) {
        event_cb(WIFI_PORT_EVT_XFER_DONE);
    }
}

// Two channels, byte wide: TX reads memory into the data register, RX reads
// the data register into memory, each paced by its DREQ.
static void dma_init(void) {
    dma_tx_chan = dma_claim_unused_channel(true);
    dma_rx_chan = dma_claim_unused_channel(true);
    volatile void *dr = &spi_get_hw(cfg->spi)->dr;

    dma_channel_config c = dma_channel_get_default_config(dma_tx_chan);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_dreq(&c, spi_get_dreq(cfg->spi, true));
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    dma_channel_configure(dma_tx_chan, &c, dr, NULL, 0, false);

    c = dma_channel_get_default_config(dma_rx_chan);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_dreq(&c, spi_get_dreq(cfg->spi, false));
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    dma_channel_configure(dma_rx_chan, &c, NULL, dr, 0, false);

    irq_add_shared_handler(DMA_IRQ_0, dma_irq_handler, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    dma_channel_set_irq0_enabled(dma_rx_chan, true);
    irq_set_enabled(DMA_IRQ_0, true);
}

/* --- Set-up ---------------------------------------------------------------- */

// Slow slew and 4 mA drive on the lines that cross the backplane. This is
// what the RP2354 was tested with; unlike the F407 (whose SPI pins needed
// GPIO_SPEED_FREQ_HIGH on Streamline power) it hasn't been tried faster.
static void pad_setup(uint pin) {
    gpio_set_slew_rate(pin, GPIO_SLEW_RATE_SLOW);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_4MA);
}

// Input from the ESP with pull-down (the edge interrupt is turned on by
// wifi_port_link_irq_enable).
static void input_setup(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_down(pin);
}

void wifi_port_rp2350_init(const wifi_port_rp2350_cfg_t *c) {
    cfg = c;

    // CS: push-pull, idle high
    gpio_init(cfg->pin_cs);
    gpio_put(cfg->pin_cs, 1);
    gpio_set_dir(cfg->pin_cs, GPIO_OUT);
    pad_setup(cfg->pin_cs);

    // EN: released (see wifi_port_en)
    gpio_init(cfg->pin_en);
    gpio_put(cfg->pin_en, 0);
    gpio_set_dir(cfg->pin_en, GPIO_IN);

    input_setup(cfg->pin_hs);
    if (cfg->pin_dr >= 0) {
        input_setup(cfg->pin_dr);
    }

    // Format the SPI before handing it the pins, so SCK goes straight to its
    // idle level and the ESP never sees a spurious clock edge.
    spi_init(cfg->spi, cfg->baud);
    spi_set_format(cfg->spi, 8, cfg->cpol ? SPI_CPOL_1 : SPI_CPOL_0, cfg->cpha ? SPI_CPHA_1 : SPI_CPHA_0,
            SPI_MSB_FIRST);
    gpio_set_function(cfg->pin_sck, GPIO_FUNC_SPI);
    gpio_set_function(cfg->pin_mosi, GPIO_FUNC_SPI);
    gpio_set_function(cfg->pin_miso, GPIO_FUNC_SPI);
    pad_setup(cfg->pin_sck);
    pad_setup(cfg->pin_mosi);
}

void wifi_port_link_init(wifi_port_event_cb_t cb) {
    event_cb = cb;
    wifi_port_cs(1);
    dma_init();

    uint64_t mask = 1ull << cfg->pin_hs;
    if (cfg->pin_dr >= 0) {
        mask |= 1ull << cfg->pin_dr;
    }
    gpio_add_raw_irq_handler_masked64(mask, gpio_irq_handler);
    irq_set_enabled(IO_IRQ_BANK0, true);
}
