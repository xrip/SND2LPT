# ch32vox — CH32V003F4P6 Editions

This branch adds a simplified bare-metal port of `py32vox` for the **WCH CH32V003F4P6** (TSSOP20, 48 MHz QingKe V2A RV32EC, 16 KB Flash, 2 KB SRAM).

Because CH32V003 has 4x less Flash and SRAM than PY32F003 and no hardware multiplier, the firmware splits into three standalone editions. All three keep the exact `PY32VOX.COM` / `PCVX.COM` mode IDs, so existing DOS drivers work without change.

## Editions

| Preset | Output Binary | Emulated Modes | Flash (of 16 KB) | SRAM (of 2 KB) | Free Stack |
| :--- | :--- | :--- | :---: | :---: | :---: |
| `ch32-psg` | `build/ch32-psg/ch32vox_psg.bin` | `0` Covox, `1` Stereo-On-1, `2` FTL, `3` DSS, `5` TNDLPT (48 kHz), `6` CMSLPT (48 kHz), `9` Dual AY8930 / Sound Master (32 kHz) | `12,416 B` (`76%`) | `1,308 B` (`64%`) | `740 B` (`164 B` peak) |
| `ch32-opl2` | `build/ch32-opl2/ch32vox_opl2.bin` | `0` Covox, `1` Stereo-On-1, `2` FTL, `3` DSS, `4` OPL2LPT (YM3812 at 24 kHz) | `11,496 B` (`70%`) | `1,640 B` (`80%`) | `408 B` (`300 B` peak) |
| `ch32-midi` | `build/ch32-midi/ch32vox_midi.bin` | `0` Covox, `1` Stereo-On-1, `2` FTL, `3` DSS, `7` DreamBlaster S2P MIDI (24-voice GM + MT-32 remap at 24 kHz stereo) | `14,704 B` (`90%`) | `1,460 B` (`71%`) | `588 B` (`476 B` peak) |
| `ch32-boot` | `build/ch32-boot/ch32vox_boot.bin` | DOS LPT bootloader (`VOXF` v1) in `1,920 B` System Boot Flash (`0x1FFFF000`) | `1,032 B` (`54%` of boot) | `0 B` static | — |

- **Zero `__mulsi3` in all three binaries:** PWM noise shaping uses shift-only `* 499`. CMS and AY use 4-bit shift-add scaling and binary shift-subtract division. OPL2 runs log-domain FM at 24 kHz (`-0.18` cents pitch error) with a 512 B quarter-wave log-sin table (`ch32/wf_rom_compact.h`). MIDI uses 256-step/octave half-wave log tables (`ch32/midi_waves_log.h`, 62 dB waveform SNR) and shift-add drum scaling.
- **0-WS SRAM hot loops and `gp` relaxation:** `gp` covers all 2 KB of SRAM in one offset. `cms_synth_sample` (`426 B`), `ch32/opl2_fm_rv32.S` (`442 B`), and `ch32/midi_kernel_rv32.S` (`292 B`) run from 0-WS `.ramfunc` SRAM. Precomputed 256-entry Flash tables remove `__udivsi3` from CMS pitch writes and low Tandy divisors.
- **Not included on CH32V003:** Mode `8` (MOS 6581 SID) does not fit. Its resonant filter needs hardware multiplies or more Flash and SRAM.

## Pinout (CH32V003F4P6 TSSOP20)

| Pin | MCU Pin | Function | DB25 LPT Pin / Connection |
| :---: | :--- | :--- | :--- |
| 1 | `PD4` | LPT `SELIN` (`EXTI4`, pull-up) | DB25 pin 17 |
| 2 | `PD5` | Audio PWM Right (`TIM2_CH4`, 96 kHz) | `1 kOhm` + `10 nF` + `10 uF` -> Jack Ring (R) |
| 3 | `PD6` | Audio PWM Left (`TIM2_CH3`, 96 kHz) | `1 kOhm` + `10 nF` + `10 uF` -> Jack Tip (L) |
| 4 | `PD7` | `NRST` | `100 nF` to `GND` |
| 5 | `PA1` | LPT `ACK` output | DB25 pin 10 |
| 6 | `PA2` | Mode button (internal pull-up) | Momentary button to `GND` |
| 7 | `VSS` | Ground | DB25 pins 18–25 (`GND`), audio jack sleeve |
| 8 | `VDD` | Power (`+5 V`) | `+5 V` supply + `100 nF` decoupling to `GND` |
| 9–16 | `PC0`–`PC7` | LPT `D0`–`D7` (single 8-bit `GPIOC->INDR` read) | DB25 pins 2–9 |
| 17 | `PD0` | LPT `STROBE` (`EXTI0`, pull-up) | DB25 pin 1 |
| 18 | `PD1` | `SWIO` (WCH-LinkE programming) | Keep free for WCH-LinkE |
| 19 | `PD2` | LPT `AUTOFEED` (`EXTI2`, pull-up) | DB25 pin 14 |
| 20 | `PD3` | LPT `INIT` (`EXTI3`, pull-up) | DB25 pin 16 |

`PD1` stays configured as `SWIO` so the board remains programmable at any time. Because this pinout omits `BUSY`/`PE`, select Stereo-On-1 or FTL manually in DOS software. All synth modes and Covox/DSS work without `BUSY`/`PE`.

## Measured Silicon Performance (48 MHz CH32V003F4P6, 1-WS Flash + 0-WS `.ramfunc`)

We measured isolated synthesis cycles with `SysTick->CNT` on a physical CH32V003F4P6 (Part Type `00-30-05-00`, 48 MHz HSI+PLL, GCC 15.2.0 `-O2`). `TIM1_UP_IRQHandler` adds `~85` cycles/sample (`8.5%` at 48 kHz, `5.7%` at 32 kHz, `4.3%` at 24 kHz).

| Workload | Native Rate (Budget) | Measured Cycles/Sample | Max Rate | Total Load (Synth + PWM ISR) |
| :--- | :---: | :---: | :---: | :---: |
| **TNDLPT 4ch / max** | 48 kHz (`1,000` c) | `109.4` / `138.0` | `438.8` / `347.8 kHz` | `19.4%` / `22.3%` |
| **CMSLPT 12ch + env / max (oct=7)** | 48 kHz (`1,000` c) | `569.3` / `755.8` | `84.3` / `63.5 kHz` | `65.4%` / `84.1%` |
| **AY CSM 3ch / Dual 6ch (compat)** | 32 kHz (`1,500` c) | `458.9` / `797.4` | `104.6` / `60.2 kHz` | `36.3%` / `58.8%` |
| **AY CSM 3ch / Dual 6ch (expanded)** | 32 kHz (`1,500` c) | `734.7` / `1,336.9` | `65.3` / `35.9 kHz` | `54.7%` / `94.8%` |
| **OPL2 1ch / 4ch / 6ch FM** | 24 kHz (`2,000` c) | `151.7` / `483.0` / `703.9` | `316.4` / `99.4` / `68.2 kHz` | `11.8%` / `28.4%` / `39.4%` |
| **OPL2 9ch FM (no fb / fb=5, wf=2)** | 24 kHz (`2,000` c) | `1,035.1` / `1,300.7` | `46.4` / `36.9 kHz` | `56.0%` / `69.3%` |
| **OPL2 6ch + rhythm** | 24 kHz (`2,000` c) | `1,130.5` | `42.5 kHz` | `60.8%` |
| **MIDI 8ch / 16ch melodic (panned)** | 24 kHz (`2,000` c) | `570.8` / `1,089.0` | `84.1` / `44.1 kHz` | `32.3%` / `58.2%` |
| **MIDI 24ch melodic (center / panned)** | 24 kHz (`2,000` c) | `1,159.9` / `1,607.2` | `41.4` / `29.9 kHz` | `61.7%` / `84.1%` |
| **MIDI 12ch mel + 4 drums (16v panned)** | 24 kHz (`2,000` c) | `1,286.4` | `37.3 kHz` | `68.1%` |
| **MIDI 20ch mel + 4 drums (24v panned)** | 24 kHz (`2,000` c) | `1,812.3` | `26.5 kHz` | `94.4%` |

### On-Chip LPT Stress Limits (200 ms Sweeps, Real `EXTI7_0` + Audio Active)

`SysTick` drove real GPIO bus pins (`PC0..PC7`, `PD0..PD4`) and triggered `EXTI7_0` via `SWIEVR` while `TIM1_UP` PWM and synthesis ran concurrently. Because `SysTick` also consumes CPU cycles, external LPT headroom is higher than these numbers.

| Workload | Highest Passing Sustained Rate | Burst Test |
| :--- | :---: | :---: |
| **Stereo-On-1** (96 kHz) | `100,000` events/s | — |
| **DSS** (48 kHz ISR, 7 kHz FIFO) | `7,000` events/s (`10k` hits `585` full writes) | — |
| **TNDLPT 4ch** (48 kHz) | `50,000` events/s (`10,000` ACKs) | `128` @ 50k: `0` drops, `0` underruns |
| **CMSLPT 12ch + env** (48 kHz) | `30,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY CSM 3ch expanded** (32 kHz) | `50,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY Dual 6ch compat** (32 kHz) | `40,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, repeated pitch** (24 kHz) | `40,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, alternating pitch** (24 kHz) | `30,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 6ch + rhythm, alternating pitch** (24 kHz) | `40,000` events/s (`50k`: `0` underruns, `157` drops) | `64` @ 100k: `0` drops, `0` underruns |
| **MIDI S2P 16v (12m + 4d, panned)** (24 kHz) | `10,000` bytes/s (3.2x MIDI baud) | `64` @ 100k (24v): `0` drops, `0` underruns |

## Building and Flashing

### Requirements

- `riscv-none-elf-gcc` (tested with xPack GCC 15.2.0), `cmake` (>= 3.21), and `ninja`
- A WCH-LinkE programmer (`wlink` or `minichlink`) connected to `VDD`, `GND`, and `PD1` (`SWIO`)

### Build

```bash
# PSG Edition (Covox, Stereo-On-1, FTL, DSS, TNDLPT, CMSLPT, Dual AY8930)
cmake --preset ch32-psg
cmake --build --preset ch32-psg

# OPL2 Edition (Covox, Stereo-On-1, FTL, DSS, OPL2LPT at 24 kHz)
cmake --preset ch32-opl2
cmake --build --preset ch32-opl2

# MIDI Edition (Covox, Stereo-On-1, FTL, DSS, DreamBlaster S2P 24-voice GM/MT-32 at 24 kHz)
cmake --preset ch32-midi
cmake --build --preset ch32-midi

# LPT Bootloader (1,032 B in 0x1FFFF000 System Boot Flash for DOS edition switching)
cmake --preset ch32-boot
cmake --build --preset ch32-boot
```

### Flash

```bash
# Initial flash via WCH-LinkE (flash bootloader once to enable DOS LPT flashing):
minichlink -w build/ch32-boot/ch32vox_boot.bin bootloader
minichlink -w build/ch32-opl2/ch32vox_opl2.bin flash -b

# Hot-swap editions or update PY32F003 directly from DOS over LPT (8086-safe):
PY32VOX FLASH CH32PSG.BIN
PY32VOX FLASH CH32OPL2.BIN
PY32VOX FLASH CH32MIDI.BIN
PY32VOX FLASH PY32VOX.BIN
```

`PY32VOX.COM FLASH` autodetects CH32V003 (`64 B` pages, `16 KB` max) and PY32F003 (`128 B` pages, `64 KB` max) over standard SPP LPT (`D0..D7`, `INIT`, `ACK`). It rejects mismatched architectures before erasing Flash. On CH32V003, hold the MODE button (`PA2`) at power-on to force recovery entry into the `0x1FFFF000` bootloader.

## Notes and Current Status

- Static RV32EC disassembly shows `0` `__mulsi3` calls in all three binaries and `0` `__udivsi3` calls in `ch32-opl2`, `ch32-midi`, and all PSG audio loops. Host tests verify `tests/ay_synth_test.c`, 100,000 compact OPL2 samples, `opl2_fm_ch16_rv32` and `midi_melodic16_rv32` bit-exactness, MIDI waveform accuracy, and CMS/Tandy output.
- On-chip SWIO self-tests verified 48 MHz PLL lock (`480` TIM1 IRQs in 10 ms at 48 kHz, `4,800` in 200 ms at 24 kHz). They also verified `EXTI7_0` dispatch, `TIM2` CH1 compare IRQs, stack watermarks, and live audio streaming for all three binaries. External LPT cable timing and analog output remain untested.
