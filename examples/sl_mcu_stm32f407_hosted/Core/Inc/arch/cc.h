/**
 * @file cc.h
 * @brief lwIP compiler/platform glue for the STM32 host (newlib, no RTOS)
 * @author STM32World <lth@stm32world.com>
 * @date 2026
 *
 * Copyright (c) 2026 STM32World <lth@stm32world.com>
 * MIT License, see the LICENSE file in the root of the repository.
 *
 * lwIP includes this through its arch.h: little endian byte order, debug
 * output and asserts through printf (USART1), and LWIP_RAND() from
 * lwip_rand() in wifi_netif.c. The RP examples use the pico-sdk's own cc.h.
 */

#ifndef ARCH_CC_H_
#define ARCH_CC_H_

#include <stdio.h>
#include <stdint.h>

#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif

#define LWIP_PLATFORM_DIAG(x)   do { printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { printf("lwip assert \"%s\" at %s:%d\n", x, __FILE__, __LINE__); while (1) { } } while (0)

uint32_t lwip_rand(void);
#define LWIP_RAND()             lwip_rand()

#endif /* ARCH_CC_H_ */
