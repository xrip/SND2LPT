# py32vox

Bare-metal DOS LPT audio card emulator for the **PY32F003F18P6TU** (TSSOP20 Pinout1, 48 MHz Cortex-M0+, 64 KB Flash, 8 KB SRAM).

Runs directly from 5 V with native 5 V LPT logic levels, zero external level shifters, and dual-timer 96 kHz 1st-order noise-shaped stereo PWM output.

## Emulated Devices

| Mode | Device | Output Rate | Notes |
| :--- | :--- | :--- | :--- |
| `0` | **Covox Speech Thing** | 96 kHz | Direct 8-bit DAC with 3-sample median glitch filter |
| `1` | **Stereo-On-1** | 96 kHz | Latched stereo DAC (`STROBE` = R, `AUTOFEED` = L, `D7` -> `BUSY` detect) |
| `2` | **FTL Sound Adapter** | 96 kHz | Direct 8-bit DAC with `SELIN` -> `PAPEREND` detect |
| `3` | **Disney Sound Source (DSS)** | 7 kHz (48 kHz ISR) | 16-byte FIFO clocked by `SELIN`, `ACK` high when full |
| `4` | **OPL2LPT (YM3812)** | 32 kHz | Custom 16-sample block synth with Thumb-1 `.ramfunc` kernels (default) |
| `5` | **TNDLPT (SN76489)** | 48 kHz | 4-voice integer square/noise synth with `ACK` handshake |
| `6` | **CMSLPT (2x SAA1099)** | 48 kHz | 12-voice stereo integer synth with noise and envelopes |

## Pinout (PY32F003F18P6TU TSSOP20 Pinout1)

The firmware uses all 17 usable GPIOs with zero EXTI conflicts. A contiguous 8-bit port on `PA0..PA7` reads `GPIOA->IDR` in one cycle (`0.38 us` edge-to-latch latency at 48 MHz).

| TSSOP20 Pin | MCU Pin | Function | DB25 LPT Pin / Connection |
| :---: | :--- | :--- | :--- |
| 19 | `PA0` | LPT `D0` | DB25 pin 2 |
| 20 | `PA1` | LPT `D1` | DB25 pin 3 |
| 1 | `PA2` | LPT `D2` (`UART1_TX` in `BENCH=1` / ISP) | DB25 pin 4 |
| 2 | `PA3` | LPT `D3` (`UART1_RX` in `BENCH=1` / ISP) | DB25 pin 5 |
| 3 | `PA4` | LPT `D4` | DB25 pin 6 |
| 4 | `PA5` | LPT `D5` | DB25 pin 7 |
| 5 | `PA6` | LPT `D6` | DB25 pin 8 |
| 6 | `PA7` | LPT `D7` (`EXTI7` in Stereo-On-1) | DB25 pin 9 |
| 16 | `PF0` | LPT `STROBE` (`EXTI0`) | DB25 pin 1 |
| 17 | `PF1` | LPT `AUTOFEED` (`EXTI1`) | DB25 pin 14 |
| 8 | `PA12` | LPT `INIT` (`EXTI12`) | DB25 pin 16 |
| 14 | `PB7` | LPT `SELIN` (`EXTI7` in FTL/DSS) | DB25 pin 17 |
| 10 | `PA13` | LPT `ACK` output (SWD released at boot) | DB25 pin 10 |
| 11 | `PA14` | LPT `BUSY` / `PAPEREND` output (SWD released at boot) | DB25 pin 11 (Stereo) or 12 (FTL) |
| 13 | `PB6` | Audio PWM Left (`TIM1_CH3` AF1, 96 kHz) | RC low-pass filter + DC-blocking cap -> Line Out L |
| 12 | `PB5` | Audio PWM Right (`TIM3_CH2` AF1, 96 kHz) | RC low-pass filter + DC-blocking cap -> Line Out R |
| 15 | `PF4` | Mode button / `BOOT0` (internal pull-down) | Momentary button to `VCC` (tap = next mode, hold at power-on = UART ISP) |
| 18 | `PF2` | `NRST` | 100 nF to `GND` (optional reset button) |
| 9 | `VCC` | Power (5 V or 3.3 V) | 5 V recommended for direct 5 V LPT TTL input + 100 nF decoupling |
| 7 | `VSS` | Ground | DB25 pins 18–25 (`GND`) |

### Recommended Audio RC Filter (per channel)

```text
PB6 (Left)  ---[ 1 kOhm ]---+---||--- Line Out L
                            |  10 uF
                           === 10 nF (fc ~ 16 kHz)
                            |
                           GND
```

Use the same filter on `PB5` for Line Out Right.

## Mode Switching

1. **Hardware button (`PF4`)**: Tap the button to `VCC` to cycle modes `0` through `6`. Hold `PF4` to `VCC` at power-on to enter the ROM UART bootloader.
2. **DOS software (`PCVX.COM`)**: Supports the `picovox` write-only LPT switching sequence (`STROBE=1`, `AUTOFEED=0`, `INIT=1`, `SELIN=0`, even-parity command byte on `D0..D7`).

## Measured Silicon Performance (48 MHz PY32F003F18P6TU)

Real `PY32F003F18P6TU` silicon (`PID=0x0440`) produced these measurements using `TIM14` at 48 MHz:

| Synth Workload | Cycles / Sample | Max Rate | CPU Load @ 48 kHz | CPU Load @ 32 kHz |
| :--- | :---: | :---: | :---: | :---: |
| **TNDLPT** (4 voices + noise) | `156` | `307.6 kHz` | `15%` | `10%` |
| **CMSLPT** (12 voices + 2 noise + envelopes) | `736` | `65.2 kHz` | `73%` | `49%` |
| **OPL2** (0 active channels) | `32` | `1500.0 kHz` | `3%` | `2%` |
| **OPL2** (1 active FM channel) | `141` | `340.4 kHz` | `14%` | `9%` |
| **OPL2** (4 active FM channels) | `408` | `117.6 kHz` | `40%` | `27%` |
| **OPL2** (all 9 active FM channels) | `851` | `56.4 kHz` | `85%` | **`56%`** |

### Production Footprint (`BENCH=0`)

- **Flash**: `21,532 B` (`33%` of 64 KB)
- **SRAM**: `4,752 B` (`.data` + `.ramfunc` = `2,904 B`, `.bss` = `1,848 B`, leaving `3,440 B` free for stack)

## Building and Flashing

### Requirements

- `arm-none-eabi-gcc`, `cmake` (>= 3.21), and `ninja`
- Python 3 + `pyserial` (for `tools/py32_flash.py`)
- Any USB-UART adapter on `PA2` (TX) / `PA3` (RX)

### Production Build (for real PC LPT port)

```bash
cmake --preset release
cmake --build --preset release
```

Keep `PY32VOX_BENCH=OFF` for LPT use so `PA2` and `PA3` remain pure `D2`/`D3` inputs. Output binary: `build/release/py32vox.bin`.

### Diagnostic / Benchmark Build (UART console on `PA2`/`PA3`, `115200 8N1`)

```bash
cmake --preset bench
cmake --build --preset bench
```

Output binary: `build/bench/py32vox.bin`. UART commands in `PY32VOX_BENCH=ON`:
- `0`–`6`: Switch active device mode
- `B`: Run real-silicon synth benchmark
- `H`: Run live hardware self-test (all GPIO inputs, `PA13`/`PA14` outputs, `PB6`/`PB5` PWM outputs, `TIM1` IRQ rates, and all EXTI lines)
- `P`: Toggle demo tone
- `R` or `~B`: Reboot into ROM ISP bootloader

### Flashing over UART ISP

Hold `PF4` (`BOOT0`) HIGH and reset the chip, then flash and byte-verify:

```bash
python tools/py32_flash.py COM4 build/release/py32vox.bin
```

If the chip already runs a `bench` build with `PF4` HIGH, add `--reboot` to enter ISP automatically without touching the board:

```bash
python tools/py32_flash.py COM4 build/bench/py32vox.bin --reboot
```

## License and Credits

- Licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).
- Inspired by [picovox](https://github.com/picovox/picovox) (LPT protocol and `PCVX.COM` mode-switch specification).
- `py32/wf_rom.h` is the log-sine lookup table from **Nuked-OPL3-fast** (Nuke.YKT / Tony Gies, LGPL-2.1+).
- `py32/square_synth.c` is a pure-C integer port derived from Aaron Giles' BSD-3-clause `square.cpp` (DREAMM / PicoGUS).
