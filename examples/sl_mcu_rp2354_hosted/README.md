# sl_mcu_rp2354_hosted

RP2354 host (Streamline MCU RP2354 blade) for an ESP32-C3 running the ESP-Hosted v3 coprocessor
firmware over SPI. It is a port of `sl_mcu_stm32f407_hosted`: the ESP is a Wi-Fi network interface,
Ethernet frames go over SPI, and lwIP runs on the RP2354. It does the same as the STM32 version:

- brings up Wi-Fi over ESP-Hosted RPC and joins the network in `wifi_secrets.h`
- gets an address with lwIP's DHCP (hostname `rp2354-` plus 6 hex digits of the unique ID)
- serves a status page on port 80, plus the `/bench/...` endpoints that `bench/wifi_bench.py` uses
- fetches UTC from `time.nist.gov:13` every 10 minutes

lwIP is the copy bundled with the pico-sdk (`pico_lwip` + `pico_lwip_arch`, lwIP 2.2), raw API with
`NO_SYS=1`, configured in `lwipopts.h`.

No RTOS. It runs as a superloop on a 1 ms tick (`systick`, counted by an SDK repeating timer, as in the
rpfun examples). The SPI transfers run from interrupts: HS/DR GPIO edges, a one-shot SDK alarm for the
HS settle time, and RX DMA completion. Received frames go to RPC and lwIP from the main loop only.

## Files

The Wi-Fi host library is shared with the STM32 examples: `esplib` is a symlink to `../../src`,
pulled into the build by `esplib/port/rp2350/esplib.cmake`.

| File | What it does |
| :--- | :--- |
| `main.c`, `main.h` | tick, LED, console, superloop; pins, SPI port and the link set-up (`wifi_port_rp2350_cfg_t`) |
| `http_server.c`, `daytime.c` | services (same code as the F407 example, apart from the tick) |
| `lwipopts.h` | lwIP configuration |
| `esplib/esp_hosted/` | ESP-Hosted SPI transport (mode 3, 1600 byte frames), init, RPC (protobuf), Wi-Fi station, lwIP netif |
| `esplib/common/` | `bench.c`, the `/bench` helpers |
| `esplib/port/rp2350/` | the Pico SDK port: spi1 + 2 DMA channels, HS/DR interrupts, 300 us HS settle alarm, EN reset |

## Pins

| Signal | RP2354 | Backplane (F407 name) | ESP32-C3 |
| :--- | :--- | :--- | :--- |
| SCK | GPIO42 (SPI1) | PA5 | GPIO6 |
| MOSI | GPIO43 (SPI1) | PA7 | GPIO7 |
| MISO | GPIO40 (SPI1) | PA6 | GPIO2 |
| CS | GPIO27 (software) | PA4 | GPIO10 |
| Handshake | GPIO10 | PC4 | GPIO3 |
| Data ready | GPIO11 | PC5 | GPIO4 |
| EN (reset) | GPIO45 (open drain) | PA3 | EN |
| Console | GPIO0/1, UART0 921600 | PA9/PA10 | |

SPI clock: 9.4 MHz (150 MHz / 16, the closest the PL022 gets to the requested 10 MHz). SCK, MOSI and CS
use slow slew and 4 mA drive.

## Build and flash

Create `wifi_secrets.h` here (git-ignored):

```c
#ifndef WIFI_SECRETS_H_
#define WIFI_SECRETS_H_

#define WIFI_SSID       "your-ssid"
#define WIFI_PASSWORD   "your-password"

#endif /* WIFI_SECRETS_H_ */
```

Open the folder in VS Code with the Raspberry Pi Pico extension, or from the command line:

```bash
export PICO_SDK_PATH=~/.pico-sdk/sdk/2.3.1 PICO_TOOLCHAIN_PATH=~/.pico-sdk/toolchain/RISCV_PICO_2_3_1_0
cmake -B build -G Ninja -DCMAKE_MAKE_PROGRAM=$HOME/.pico-sdk/ninja/v1.12.1/ninja . && cmake --build build
```

The default board is `sl_mcu_rp2354` (Streamline MCU RP2354). For the Streamline MCU RP2350 blade (RP2350B
with external 16 MB flash, same pins), build with `-DPICO_BOARD=sl_mcu_rp2350`, e.g. into `build_rp2350`.
Both board headers are in `boards/include/`. The board also sets the name on the console and status page
and the DHCP hostname prefix (`rp2354-` or `rp2350-`).

It builds for the RP2350's Hazard3 RISC-V cores (`PICO_PLATFORM rp2350-riscv`, toolchain
`RISCV_PICO_2_3_1_0`). For the Arm Cortex-M33 cores, set `PICO_PLATFORM rp2350` and an Arm toolchain such
as `14_2_Rel1` in `CMakeLists.txt` (see the rpfun README); both were tested.

Flash as in rpfun: a rescue reset first (it halts the Arm core 0 in the bootrom, whatever architecture the
image in flash is for), then program through the Arm side; the bootrom starts the RISC-V cores for a
RISC-V image by itself. The VS Code Flash task does the same.

```bash
OCD=~/.pico-sdk/openocd/0.12.0+dev
$OCD/openocd -s $OCD/scripts -f interface/cmsis-dap.cfg -f target/rp2350-rescue.cfg -c "adapter speed 1000; reset halt; exit"
$OCD/openocd -s $OCD/scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 1000; program build/main.elf verify reset exit"
```

The C3 must run `firmware/esp32c3_esp_hosted.bin`. Halt the RP2354 first (its EN reset would cut the
ESP flash short):

```bash
$OCD/openocd -s $OCD/scripts -f interface/cmsis-dap.cfg -f target/rp2350-rescue.cfg -c "adapter speed 1000; reset halt; exit"
```

```bash
esptool --chip esp32c3 -p /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_<MAC>-if00 -b 921600 write_flash 0x0 ../../firmware/esp32c3_esp_hosted.bin
```

## Measured (2026-12-10, `wifi_bench.py --quick`)

RISC-V builds (2026-12-16, C3, quick bench): on the Streamline MCU RP2350 blade 0 SPI errors and all 12
transfers OK (RP2350 → PC 1 MB 1.16 Mbit/s, PC → RP2350 1 MB 3.34 Mbit/s, boot to IP 3.8 s); on the
RP2354 three runs with 0 SPI errors, 2 of 36 PC → RP2354 transfers failed (an Arm build in between: 0 of 12).

Measured with the first version of this example, which had its own copy of the protocol code (since
moved into the shared library unchanged apart from the port layer).
Re-tested on 2026-12-16 on the shared library (ESP32-C3, quick bench, two runs): all transfers OK, 0 SPI
errors, RP2354 → PC 1 MB 0.9-1.2 Mbit/s, PC → RP2354 1 MB 3.0-4.4 Mbit/s, ping 6-7 ms median (a noisy
day on the air).

| | RP2354 | F407 (docs/benchmark.md) |
| :--- | ---: | ---: |
| Ping 56 B median / p95 | 5.8 / 8.2 ms | 5.3 / 8.9 ms |
| HTTP transaction median | 22.1 ms | 18.5 ms |
| RP2354 → PC, 256 KB / 1 MB | 3.92 / 1.16 Mbit/s | 1.91 Mbit/s (1 MB) |
| PC → RP2354, 1 MB | 4.18 Mbit/s | 4.72 Mbit/s |
| Boot to IP | 4.8 s | 3.8 s |
| SPI errors (checksum / header / spi) | 0 / 0 / 0 | 0 |

Flash: 138 KB text; RAM: 75 KB (the SPI frame queues, 8 × 1600 bytes, and lwIP's 16 KB heap and
pbuf pool).
