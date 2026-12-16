# sl_mcu_rp2354_at

RP2354 host (Streamline MCU RP2354 blade) for an ESP32-C3 running ESP-AT over SPI. It is a port of
`sl_mcu_stm32f407_at`: the TCP/IP stack runs on the ESP, and the RP2354 drives it with AT commands.
It does the same as the STM32 version:

- joins the Wi-Fi network in `wifi_secrets.h` (DHCP hostname `rp2354-` plus 6 hex digits of the unique ID)
- serves a status page on port 80, plus the `/bench/...` endpoints that `bench/wifi_bench.py` uses
- fetches UTC from `time.nist.gov:13` every 10 minutes

No RTOS. It runs as a superloop on a 1 ms tick (`systick`, counted by an SDK repeating timer, as in the
rpfun examples). The SPI transfers run from interrupts (HS GPIO edge and RX DMA completion).

## Files

The Wi-Fi host library is shared with the STM32 examples: `esplib` is a symlink to `../../src`,
pulled into the build by `esplib/port/rp2350/esplib.cmake`.

| File | What it does |
| :--- | :--- |
| `main.c`, `main.h` | tick, LED, console, superloop; pins, SPI port and the link set-up (`wifi_port_rp2350_cfg_t`) |
| `http_server.c`, `daytime.c` | services (same code as the F407 example, apart from the tick) |
| `esplib/esp_at/` | ESP-AT SPI transport (slave HD protocol, mode 0), AT parser, Wi-Fi join, TCP server, links |
| `esplib/common/` | `bench.c`, the `/bench` helpers |
| `esplib/port/rp2350/` | the Pico SDK port: spi1 + 2 DMA channels, HS interrupt, EN reset |

## Pins

| Signal | RP2354 | Backplane (F407 name) | ESP32-C3 |
| :--- | :--- | :--- | :--- |
| SCK | GPIO42 (SPI1) | PA5 | GPIO6 |
| MOSI | GPIO43 (SPI1) | PA7 | GPIO7 |
| MISO | GPIO40 (SPI1) | PA6 | GPIO2 |
| CS | GPIO27 (software) | PA4 | GPIO10 |
| Handshake | GPIO10 | PC4 | GPIO3 |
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

The C3 must run `firmware/esp32c3_esp_at.bin`. Halt the RP2354 first (its EN reset would cut the ESP
flash short):

```bash
$OCD/openocd -s $OCD/scripts -f interface/cmsis-dap.cfg -f target/rp2350-rescue.cfg -c "adapter speed 1000; reset halt; exit"
```

```bash
esptool --chip esp32c3 -p /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_<MAC>-if00 -b 921600 write_flash 0x0 ../../firmware/esp32c3_esp_at.bin
```

## Measured (2026-12-10, `wifi_bench.py --quick`)

RISC-V build on the Streamline MCU RP2350 blade (2026-12-16, C3, two quick benches): link and NIST time
first try, all 24 transfers OK, 0 SPI errors, RP2350 → PC 1 MB 0.41-0.46 Mbit/s, PC → RP2350 1 MB
1.92-2.07 Mbit/s, boot to IP 3.5 s.

Measured with the first version of this example, which had its own copy of the protocol code (since
moved into the shared library unchanged apart from the port layer).
Re-tested on 2026-12-16 on the shared library (ESP32-C3, quick bench, two runs): all transfers OK, 0 SPI
errors, RP2354 → PC 1 MB 0.47 Mbit/s, PC → RP2354 1 MB 1.99-2.03 Mbit/s, ping 2.5 ms median.

| | RP2354 | F407 (docs/benchmark.md) |
| :--- | ---: | ---: |
| Ping 56 B median / p95 | 2.2 / 5.6 ms | 2.1 / 6.0 ms |
| HTTP transaction median | 34.1 ms | 35.2 ms |
| RP2354 → PC, 1 MB | 0.47 Mbit/s (1 of 2 ok) | 0.39 Mbit/s |
| PC → RP2354, 1 MB | 2.06 Mbit/s | 2.10 Mbit/s |
| Boot to IP | 3.5 s | 2.4 s |
| SPI errors | seq 0, len 0, 1 timed-out transfer | 0 |

The failed large RP2354 → PC transfer is the same ESP-AT stall the F407 shows (5 of about 45 there).
Flash: 89 KB text (the pico-sdk's stdio and runtime are bigger than the F407's HAL).
