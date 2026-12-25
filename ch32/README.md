# ch32vox — CH32V003F4P6 Editions

This branch adds a simplified bare-metal port of `py32vox` for the **WCH CH32V003F4P6** (TSSOP20, 48 MHz QingKe V2A RV32EC, 16 KB Flash, 2 KB SRAM).

Because CH32V003 has 4x less Flash and SRAM than PY32F003 and no hardware multiplier, the firmware splits into two standalone editions. Both keep the exact `PY32VOX.COM` / `PCVX.COM` mode IDs, so existing DOS drivers work without change.

## Editions

| Preset | Output Binary | Emulated Modes | Flash (of 16 KB) | SRAM (of 2 KB) | Free Stack |
| :--- | :--- | :--- | :---: | :---: | :---: |
| `ch32-psg` | `build/ch32-psg/ch32vox_psg.bin` | `0` Covox, `1` Stereo-On-1, `2` FTL, `3` DSS, `5` TNDLPT (48 kHz), `6` CMSLPT (48 kHz), `9` Dual AY8930 / Sound Master (32 kHz) | `10,908 B` (`67%`) | `880 B` (`43%`) | `1,168 B` |
| `ch32-opl2` | `build/ch32-opl2/ch32vox_opl2.bin` | `0` Covox, `1` Stereo-On-1, `2` FTL, `3` DSS, `4` OPL2LPT (YM3812 at 24 kHz) | `12,816 B` (`78%`) | `1,204 B` (`59%`) | `844 B` |

- **Zero `__mulsi3` in both binaries:** PWM noise shaping uses shift-only `* 499`. CMS and AY use 4-bit shift-add scaling and binary shift-subtract division. OPL2 runs log-domain FM at 24 kHz (`-0.18` cents pitch error) with a 512 B quarter-wave log-sin table (`ch32/wf_rom_compact.h`).
- **Not included on CH32V003:** Mode `7` (S2P MIDI) and Mode `8` (MOS 6581 SID) do not fit. They need more Flash or SRAM, or a hardware multiplier.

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

## Estimated RV32EC Performance (Unicorn 2.1.4, 48 MHz 1-WS Flash Model)

Instruction counts come from running the compiled RV32EC binaries in Unicorn 2.1.4. Total load includes `TIM1_UP_IRQHandler` (`106..143` cycles/sample) and excludes LPT `EXTI` interrupts (`92..192` cycles/write).

| Workload | Rate (Budget) | Synth Insns/s | Total Load (Synth + PWM ISR) |
| :--- | :---: | :---: | :---: |
| **TNDLPT 4ch / max** | 48 kHz (`1,000` c) | `50` / `65` | `18%..25%` / `20%..27%` |
| **CMSLPT 12ch + env / max** | 48 kHz (`1,000` c) | `351` / `447` | `62%..84%` / `76%..103%` |
| **AY CSM 3ch / Dual 6ch (compat)** | 32 kHz (`1,500` c) | `234` / `408` | `31%..42%` / `49%..67%` |
| **AY CSM 3ch / Dual 6ch (expanded)** | 32 kHz (`1,500` c) | `362` / `656` | `45%..62%` / `77%..104%` |
| **OPL2 4ch / 6ch FM** | 24 kHz (`2,000` c) | `355` / `524` | `31%..41%` / `43%..57%` |
| **OPL2 9ch FM (no fb / fb=5, wf=2)** | 24 kHz (`2,000` c) | `778` / `838` | `60%..81%` / `65%..87%` |
| **OPL2 6ch + rhythm** | 24 kHz (`2,000` c) | `598` | `50%..67%` |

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
```

### Flash

```bash
wlink flash build/ch32-psg/ch32vox_psg.bin
# or
wlink flash build/ch32-opl2/ch32vox_opl2.bin
```

## Notes and Current Status

- Static RV32EC disassembly shows `0` `__mulsi3` calls and `0` `__udivsi3` calls in audio loops. Host tests verify `tests/ay_synth_test.c`, 100,000 compact OPL2 samples, and CMS/Tandy output.
- Hardware timing on physical CH32V003F4P6 silicon remains unmeasured.
