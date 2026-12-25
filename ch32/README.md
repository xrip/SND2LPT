# ch32vox — CH32V003F4P6 Editions

Use this guide for the **WCH CH32V003F4P6** (TSSOP20, 48 MHz QingKe V2A RV32EC, 16 KB Flash, 2 KB SRAM).

Choose one of three firmware editions. Each edition uses the same board and the original DOS mode numbers. For the other board, see the [PY32F003 instructions](../README.md#pcb-kicad-10).

## Universal CH32 assembly

Use the [universal PCB guide](../pcb/README.md) for the six-pin J4 board. Fit U2 on the back. Omit U1, R3 and R4. J4 pin 5 connects to PD1. J4 pin 6 connects to PA2. There is no NRST header pin or MODE switch. The firmware editions below work with either CH32 layout.

## CH32V003 board

The following pictures and four-pin J4 instructions describe the earlier dedicated board.

| Component side | Solder side |
| --- | --- |
| ![CH32V003 with SWIO header](../docs/ch32/ch32vox_3d_top.png) | ![CH32V003 ground pour and control lines](../docs/ch32/ch32vox_3d_bottom.png) |

[KiCad project](../pcb/ch32vox.kicad_pro) · [Schematic](../docs/ch32/ch32vox.svg) · [Board](../pcb/ch32vox.kicad_pcb) · [Interactive BOM](../docs/ch32/ibom.html) · [DIY guide](../diy/ch32/workshop.pdf)

Open `docs/viewer.html` from a local checkout. Select **CH32V003**. Use **PCB only** to inspect the component placement. Select **Copper** to inspect the tracks.

**Check the board marking before soldering U1.** The CH32 and PY32 use different pin assignments. The CH32 board has a triangular pin 1 mark at the lower right with J1 on the left. Use the 0.65 mm TSSOP20 footprint. Connect VDD to pin 9 and VSS to pin 7. Pin 8 carries STROBE. See the [WCH package drawing, section 2.1](https://akizukidenshi.com/goodsaffix/CH32V003.pdf#page=12).

- Use the same 41.5 × 39 × 1.6 mm outline, USB power input, audio jack and [snap-fit case](../case/README.md).
- Fit R1 and R2 (1 kΩ), C1 and C2 (100 nF), C3 and C4 (10 nF), and C5 and C6 (10 µF). The positive leads of C5 and C6 face the filters.
- Leave DB25 pins 11, 12, 13 and 15 open. This board has no R3 or R4. Pin 10 provides ACK.
- SW1 connects PA2 to ground. PA2 has an internal pull-up.
- Read J4 from the square pad. Pin 1 is +5 V, pin 2 is GND, pin 3 is SWIO and pin 4 is NRST. Use WCH-LinkE for initial programming. Disconnect the DB25 first. Use one power supply at a time. The PY32 UART flasher cannot program this board.
- Check the host logic levels before connection. The board connects the LPT lines directly to the MCU.

The [MCU pin map](../docs/ch32/pinout.svg) shows both sides of the package. Use the separate CH32 wiring plan for perfboard.

![CH32V003 pin map](../docs/ch32/pinout.svg)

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
| 8 | `PD0` | LPT `STROBE` (`EXTI0`, pull-up) | DB25 pin 1 |
| 9 | `VDD` | Power (`+5 V`) | `+5 V` supply + `100 nF` decoupling to `GND` |
| 10–17 | `PC0`–`PC7` | LPT `D0`–`D7` (single 8-bit `GPIOC->INDR` read) | DB25 pins 2–9 |
| 18 | `PD1` | `SWIO` (WCH-LinkE programming) | Keep free for WCH-LinkE |
| 19 | `PD2` | LPT `AUTOFEED` (`EXTI2`, pull-up) | DB25 pin 14 |
| 20 | `PD3` | LPT `INIT` (`EXTI3`, pull-up) | DB25 pin 16 |

`PD1` stays configured as `SWIO` so the board remains programmable at any time. Because this pinout omits `BUSY`/`PE`, select Stereo-On-1 or FTL manually in DOS software. The available synth modes and Covox/DSS work without `BUSY`/`PE`. The full `PY32VOX DIAG` echo protocol is specific to the PY32 firmware. Use `PY32VOX PINS` with a meter and the CH32 table above. Follow the DB25 numbers. Ignore the PY32 pin numbers on the DOS screen.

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

`PY32VOX.COM FLASH` autodetects CH32V003 (`64 B` pages, `16 KB` max) and PY32F003 (`128 B` pages, `64 KB` max) over standard SPP LPT (`D0..D7`, `INIT`, `ACK`). It rejects mismatched architectures before erasing Flash. The VOXF loader checks PA2 when it starts. A low level requests recovery. PA2 cannot force a broken application to start that loader. Keep SWIO accessible.

## Board checks

KiCad 10.0.9 reported zero ERC and DRC violations and no differences between the schematic and the PCB nets. A STEP check found no solid overlap with the tray, button or lid. Check the connector fit, LPT levels and audio quality on the first physical build.

## Notes and Current Status

- Static RV32EC disassembly shows `0` `__mulsi3` calls in all three binaries and `0` `__udivsi3` calls in `ch32-opl2`, `ch32-midi`, and all PSG audio loops. Host tests check `tests/ay_synth_test.c`, 100,000 compact OPL2 samples, `opl2_fm_ch16_rv32` and `midi_melodic16_rv32` bit-exactness, MIDI waveform accuracy, and CMS/Tandy output.
- On-chip SWIO self-tests checked 48 MHz PLL lock (`480` TIM1 IRQs in 10 ms at 48 kHz, `4,800` in 200 ms at 24 kHz). They also checked `EXTI7_0` dispatch, `TIM2` CH1 compare IRQs, stack watermarks, and live audio streaming for all three binaries. External LPT cable timing and analog output remain untested.
