/**
 * @file bench.c
 * @brief Boot timing and benchmark helpers, shared by both host stacks
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * bench_mark() records the first time each boot event happens (in
 * wifi_port_millis(), 0 meaning not yet), for the /bench/stats timing lines.
 * bench_fill() and bench_check() produce and verify the printable test
 * pattern for /bench/tx and /bench/rx, indexed by the byte offset in the
 * whole transfer so a body can be handled in chunks of any size. See
 * bench.h for the endpoints.
 */

#include <stdlib.h>
#include <string.h>
#include "bench.h"
#include "wifi_port.h"

static uint32_t ticks[BENCH_EVENT_COUNT];

void bench_mark(bench_event_t ev) {
    if (ev < BENCH_EVENT_COUNT && !ticks[ev]) {
        uint32_t t = wifi_port_millis();
        ticks[ev] = t ? t : 1;
    }
}

uint32_t bench_tick(bench_event_t ev) {
    return ev < BENCH_EVENT_COUNT ? ticks[ev] : 0;
}

void bench_fill(uint8_t *buf, size_t len, uint32_t index) {
    uint32_t p = index % 94u;
    for (size_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t) ('!' + p);
        if (++p == 94u) {
            p = 0;
        }
    }
}

uint32_t bench_check(const uint8_t *data, size_t len, uint32_t index) {
    uint32_t bad = 0;
    uint32_t p = index % 94u;
    for (size_t i = 0; i < len; ++i) {
        if (data[i] != (uint8_t) ('!' + p)) {
            bad++;
        }
        if (++p == 94u) {
            p = 0;
        }
    }
    return bad;
}

bench_request_t bench_parse(const char *method, const char *path, uint32_t *n) {
    *n = 0;
    if (strncmp(path, "/bench/", 7) != 0) {
        return BENCH_NONE;
    }
    const char *q = strstr(path, "n=");
    if (q) {
        unsigned long v = strtoul(q + 2, NULL, 10);
        *n = v > BENCH_MAX_BYTES ? BENCH_MAX_BYTES : (uint32_t) v;
    }
    const char *what = path + 7;
    if (strcmp(method, "GET") == 0 && strncmp(what, "tx", 2) == 0) {
        return BENCH_TX;
    }
    if (strcmp(method, "POST") == 0 && strncmp(what, "rx", 2) == 0) {
        return BENCH_RX;
    }
    if (strcmp(method, "GET") == 0 && strncmp(what, "stats", 5) == 0) {
        return BENCH_STATS;
    }
    return BENCH_NONE;
}

uint32_t bench_spi_hz(void) {
    return wifi_port_spi_hz();
}
