# py32vox

`py32vox` is a bare-metal DOS LPT audio card emulator for the **PY32F003F18P6TU** (TSSOP20 Pinout1, Cortex-M0+, 64 KB Flash, 8 KB SRAM).

The board uses a 5 V supply and connects directly to compatible LPT ports. Two hardware timers generate `96 kHz` stereo PWM audio with 1st-order noise shaping.

| Assembled | Exploded view |
| :---: | :---: |
| [![py32vox in its snap-fit case with the orange MODE button](case/hero.jpg)](https://xrip.github.io/py32vox/docs/viewer.html) | [![Lid, MODE button, populated PCB and tray](case/exploded.jpg)](https://xrip.github.io/py32vox/docs/viewer.html) |

**[Open the 3D viewer](https://xrip.github.io/py32vox/docs/viewer.html)** · [Print the case](case/print.3mf) · [Assembly guide](case/README.md)

Drag to rotate the model. Select **Explode** to separate the parts, or use the slider to stop at any point. Select **PCB only** to inspect the components or **Copper** to follow the traces on each side.

## Emulated Devices

| Mode | Device | Output Rate | Notes |
| :--- | :--- | :--- | :--- |
| `0` | **Covox Speech Thing** | 96 kHz | Direct 8-bit DAC with 3-sample median glitch filter |
| `1` | **Stereo-On-1** | 96 kHz | Latched stereo DAC (`STROBE` = R, `AUTOFEED` = L, `D7` -> `BUSY` detect) |
| `2` | **FTL Sound Adapter** | 96 kHz | Direct 8-bit DAC with `SELIN` -> `PAPEREND` detect |
| `3` | **Disney Sound Source (DSS)** | 7 kHz (48 kHz ISR) | 16-byte FIFO clocked by `SELIN`, `ACK` high when full |
| `4` | **OPL2LPT (YM3812)** | 32 kHz | Custom 16-sample block synth with Thumb-1 `.ramfunc` kernels (default) |
| `5` | **TNDLPT (NCR 8496 / SN76489)** | 48 kHz | 4-voice Tandy PSG with `ACK` handshake and DAC speech support |
| `6` | **CMSLPT (2x SAA1099)** | 48 kHz | 12-voice stereo integer synth with noise and envelopes |
| `7` | **DreamBlaster S2P (GM MIDI)** | 24 kHz | 24-voice stereo 6-wave wavetable + drum GM synth with auto MT-32 remap (`PY32VOX MIDI`, `SoftMPU`, `S2PPATCH`) |
| `8` | **Innovation SSI-2001 (MOS 6581 SID)** | 32 kHz | 3-voice MOS 6581 + Thumb-1 2x-oversampled SVF filter + `$D418` digi (`PY32VOX SID`) |
| `9` | **Covox Sound Master / Dual AY8930** | 32 kHz | 2x AY8930 (compatible + expanded modes), `R14`/`R15` stereo, 8-bit DAC (`PY32VOX AY`, `LPT-AY`) |

## PCB (KiCad 10)

| Component side | Solder side |
| :---: | :---: |
| ![Top of the PCB with the DB25, USB-C socket, MODE switch and stereo jack](docs/py32vox_3d_top.png?v=7884c70) | ![Bottom of the PCB with the ground pour, routing and DB25 pads](docs/py32vox_3d_bottom.png?v=7884c70) |

The [two-layer board](pcb/) measures **41.5 × 39.0 mm** and is **1.6 mm** thick. The [interactive BOM](https://xrip.github.io/py32vox/docs/ibom.html) highlights each part and its connections as you assemble the board.

- **DB25 edge-straddle mount**: Slide a solder-cup male DB25 connector onto the left board edge. Solder pins `1–13` on top (`F.Cu`) and pins `14–25` on bottom (`B.Cu`). The `39.0 mm` width clears the `47.04 mm` DB25 mounting screws.
- **Hybrid THT + SMD passives**: All resistors and capacitors (`R1–R4`, `C1–C6`) accept through-hole leads, SMD `1206`, or tight SMD `0805`, with single-line `Ref Value` silkscreen labels.
- **Right-edge interface row**: One edge aligns a hybrid USB-C footprint (`J2`, 4-pin module or bare 6-pin SMD socket), `MODE/BOOT0` switch (`SW1`), and `3.5 mm` stereo jack (`J3`, CUI `SJ1-3523N`). The board also provides a 4-pin `2.54 mm` UART ISP header (`J4`) and dual `330 Ohm` `PA14` resistors (`R3`, `R4`).

J2 is for 5 V power only. Use a USB-A to USB-C cable from the PC with the bare socket. Its CC pins are open, so a USB-C to USB-C source may leave power off. For USB-C to USB-C operation, use a breakout module with a separate 5.1 kΩ pull-down on each CC pin.

## Wiring Guide (PY32F003F18P6TU on SSOP20-to-DIP20 Adapter)

![PY32F003F18P6TU LPT Wiring Diagram](PY32F003F18P6TU.png)

The firmware uses all 17 usable GPIOs with zero EXTI conflicts. A contiguous 8-bit port on `PA0..PA7` reads `GPIOA->IDR` in one cycle (`0.38 us` edge-to-latch latency at 48 MHz).

### Adapter Pin-to-Pin Map (Top View, IC Side Up)

```text
                           SSOP20 -> DIP20 ADAPTER
                             (Top view, IC up)
                            +-----------------+
DB25 #4  (D2 / ISP TX)  <-- | [1] PA2  PA1 20 | --> DB25 #3  (D1)
DB25 #5  (D3 / ISP RX)  <-- |  2  PA3  PA0 19 | --> DB25 #2  (D0)
DB25 #6  (D4)           <-- |  3  PA4  PF2 18 | --> NRST (100 nF to GND)
DB25 #7  (D5)           <-- |  4  PA5  PF1 17 | --> DB25 #14 (AUTOFEED)
DB25 #8  (D6)           <-- |  5  PA6  PF0 16 | --> DB25 #1  (STROBE)
DB25 #9  (D7)           <-- |  6  PA7  PF4 15 | --> Mode/BOOT0 btn -> +5 V
DB25 #18-25 (GND)       <-- |  7  VSS  PB7 14 | --> DB25 #17 (SELIN)
DB25 #16 (INIT)         <-- |  8  PA12 PB6 13 | --> Audio L (1k + 10nF + 10uF)
+5 V + 100 nF to GND    <-- |  9  VCC  PB5 12 | --> Audio R (1k + 10nF + 10uF)
DB25 #10 (ACK out)      <-- | 10  PA13 PA14 11| --> DB25 #11 (BUSY) or #12 (PE)
                            +-----------------+
```

### Step-by-Step Assembly

1. **Power (`+5 V` and `GND`)**: Connect `+5 V` from USB or the PC to adapter pin `9` (`VCC`). Connect `GND` to adapter pin `7` (`VSS`). Place a `100 nF` ceramic capacitor close to pins `9` and `7`. Connect pin `7` (`VSS`) to DB25 pins `18–25` (`GND`) and to the 3.5 mm audio jack sleeve.
2. **Reset (`NRST`)**: Connect a `100 nF` capacitor between adapter pin `18` (`PF2`) and `GND`. Add an optional momentary reset button across this capacitor.
3. **LPT Data Bus (`D0..D7`)**: Connect adapter pins `19, 20, 1, 2, 3, 4, 5, 6` (`PA0..PA7`) directly to DB25 pins `2..9`. At 5 V, the specified input HIGH minimum is 3.5 V. Check the host output levels and the voltage tolerance of its status inputs. Use level conversion for incompatible ports.
4. **LPT Control Inputs**:
   - Connect pin `16` (`PF0`) to DB25 `#1` (`STROBE`).
   - Connect pin `17` (`PF1`) to DB25 `#14` (`AUTOFEED`).
   - Connect pin `8` (`PA12`) to DB25 `#16` (`INIT`).
   - Connect pin `14` (`PB7`) to DB25 `#17` (`SELIN`).
5. **LPT Status Outputs**: Connect pin `10` (`PA13`) to DB25 `#10` (`ACK`). Connect pin `11` (`PA14`) to DB25 `#11` (`BUSY`) for almost all setups (see the `PA14` table below).
6. **Mode / ISP Button**: Connect a momentary button between adapter pin `15` (`PF4`) and `+5 V`. Do not add an external pull-down resistor, because the firmware enables the internal pull-down on `PF4`.
7. **Stereo Audio Output**: Build one RC low-pass filter on pin `13` (`PB6`, Left) and one on pin `12` (`PB5`, Right):

```text
Pin 13 PB6 (Left)  ---[ 1 kOhm ]---+---||--- 3.5 mm Jack Tip (L)
                                   |  10 uF
                                  === 10 nF (fc ~ 16 kHz)
                                   |
                                  GND

Pin 12 PB5 (Right) ---[ 1 kOhm ]---+---||--- 3.5 mm Jack Ring (R)
                                   |  10 uF
                                  === 10 nF (fc ~ 16 kHz)
                                   |
                                  GND

3.5 mm Jack Sleeve --------------- GND (Pin 7 VSS)
```

### Choosing the `PA14` Connection (Adapter Pin 11 — Optional)

Connecting `PA14` is completely optional. Audio playback works without it. `PA14` provides automatic hardware detection only in Stereo-On-1 and FTL modes.

You can leave `PA14` unconnected, or hardwire it to `#11` (`BUSY`) or `#12` (`PE`) for a single game (*Dungeon Master*). To support both modes, use a jumper or two `330 Ohm` resistors:

| Connection for `PA14` | What It Enables |
| :--- | :--- |
| **DB25 `#11` (`BUSY`)** *(recommended default)* | Adds **Stereo-On-1** autodetection for DOS trackers (`ModPlay`, `Inertia Player`, etc.). |
| **Leave unconnected** *(optional)* | **Covox, DSS, OPL2LPT, TNDLPT, CMSLPT, S2P MIDI, SSI-2001 SID, and Sound Master AY** work with no loss. Stereo-On-1 also works in players that support manual selection. |
| **DB25 `#12` (`PE`)** *(hardwired for one game)* | Adds **FTL Sound Adapter** autodetection (used mainly by PC *Dungeon Master*). |
| **3-pin header + jumper** (`#11` / `PA14` / `#12`) | Lets you switch between Stereo-On-1 and FTL autodetection without resoldering. |
| **Two `330 Ohm` resistors to `#11` and `#12`** | Enables both Stereo-On-1 and FTL autodetection with no jumper. Safe on all LPT ports (`#11` and `#12` are hardware inputs only, and `330 Ohm` limits fault current to `<= 15 mA`). |

### Pinout Reference Table

| Adapter Pin | MCU Pin | Function | DB25 LPT Pin / Connection |
| :---: | :--- | :--- | :--- |
| 1 | `PA2` | LPT `D2` (`UART1_TX` during ROM ISP) | DB25 pin 4 |
| 2 | `PA3` | LPT `D3` (`UART1_RX` during ROM ISP) | DB25 pin 5 |
| 3 | `PA4` | LPT `D4` | DB25 pin 6 |
| 4 | `PA5` | LPT `D5` | DB25 pin 7 |
| 5 | `PA6` | LPT `D6` | DB25 pin 8 |
| 6 | `PA7` | LPT `D7` (`EXTI7` in Stereo-On-1) | DB25 pin 9 |
| 7 | `VSS` | Ground | DB25 pins 18–25 (`GND`), audio jack sleeve |
| 8 | `PA12` | LPT `INIT` (`EXTI12`) | DB25 pin 16 |
| 9 | `VCC` | Power (`+5 V`) | `+5 V` supply + `100 nF` decoupling to `GND` |
| 10 | `PA13` | LPT `ACK` output (SWD released at boot) | DB25 pin 10 |
| 11 | `PA14` | LPT `BUSY` / `PAPEREND` output (SWD released at boot) | DB25 pin 11 (Stereo) or 12 (FTL) |
| 12 | `PB5` | Audio PWM Right (`TIM3_CH2` AF1, 96 kHz) | RC filter + `10 uF` cap -> Jack Ring (R) |
| 13 | `PB6` | Audio PWM Left (`TIM1_CH3` AF1, 96 kHz) | RC filter + `10 uF` cap -> Jack Tip (L) |
| 14 | `PB7` | LPT `SELIN` (`EXTI7` in FTL/DSS/SID/AY) | DB25 pin 17 |
| 15 | `PF4` | Mode button / `BOOT0` (internal pull-down) | Momentary button to `+5 V` |
| 16 | `PF0` | LPT `STROBE` (`EXTI0`) | DB25 pin 1 |
| 17 | `PF1` | LPT `AUTOFEED` (`EXTI1`) | DB25 pin 14 |
| 18 | `PF2` | `NRST` | `100 nF` to `GND` (optional reset button) |
| 19 | `PA0` | LPT `D0` | DB25 pin 2 |
| 20 | `PA1` | LPT `D1` | DB25 pin 3 |

## Mode Switching and Universal DOS Driver

1. **Hardware button (`PF4`)**: Tap the button to `VCC` to cycle modes `0` through `9`. Hold `PF4` to `VCC` at power-on to enter the ROM UART bootloader.
2. **All-in-one DOS utility ([dos/PY32VOX.COM](dos/PY32VOX.COM))**: Switches hardware modes on any 8086 or later DOS PC. For all six synth modes (`OPL2`, `TND`, `CMS`, `MIDI` UART, `SID`, and `AY`), it also loads a `1.5 KB` port-trapping TSR and unloads any previous instance automatically.

```bat
PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
PY32VOX STATUS | UNLOAD | LIST | HELP
```

```bat
PY32VOX COVOX          REM Mode 0: Covox Speech Thing (direct LPT, no TSR)
PY32VOX STEREO         REM Mode 1: Stereo-On-1 (direct LPT, no TSR)
PY32VOX FTL            REM Mode 2: FTL Sound Adapter (direct LPT, no TSR)
PY32VOX DSS            REM Mode 3: Disney Sound Source (direct LPT, no TSR)
PY32VOX OPL2           REM Mode 4: AdLib / OPL2LPT (TSR 0x388-0x389)
PY32VOX TND            REM Mode 5: Tandy 3-Voice (TSR 0x0C0)
PY32VOX CMS            REM Mode 6: Game Blaster / CMS (TSR 0x220-0x22F)
PY32VOX MIDI           REM Mode 7: GM MIDI UART (TSR 0x330-0x331)
PY32VOX SID            REM Mode 8: Innovation SSI-2001 (TSR 0x280-0x29F, add ENT for 0x200)
PY32VOX AY             REM Mode 9: Covox Sound Master (TSR 0x220-0x22F)
```

Aliases `TANDY`, `S2P`, `SSI`, `CSM`, and `SM` also work. Pass a custom card port as `PORTxxx` or bare hex (for example `PY32VOX SID 2A0 ENT` or `PY32VOX AY 240`). On 8086/286 PCs, `PY32VOX` switches hardware mode and skips TSR loading automatically for native `*2LPT` software. On 386+ PCs, add `NOTSR` to switch hardware mode without loading the TSR. Original `PCVX.COM` from [picovox/DOS](https://github.com/picovox/DOS/releases) still switches modes, but it reports a timeout because `py32vox` leaves `SLCT` and `ERR` unconnected.

## DOS Software and Setup

The DAC modes (`0` through `3`) need no TSR. Select Covox, Stereo-On-1, FTL, or Disney Sound Source directly in your DOS game or tracker.

For synth modes (`4` through `9`), [dos/PY32VOX.COM](dos/PY32VOX.COM) switches the device and loads a `1.5 KB` `EMM386 4.46+` (`DEVICE=C:\DOS\EMM386.EXE NOEMS` in `CONFIG.SYS`) or `QEMM 7.03+` port-trapping TSR in one step. You can also load it into upper memory with `LH PY32VOX ...`. For Intelligent-mode MIDI games, XT/286 PCs, or protected-mode games, use `NOTSR` with the optional external tools below:

| Mode | Built-In `PY32VOX.COM` Command | Optional External Tools |
| :--- | :--- | :--- |
| `0`–`3` **Covox / Stereo / FTL / DSS** | `PY32VOX COVOX` (or `STEREO`, `FTL`, `DSS`) | None (built into games and trackers) |
| `4` **OPL2LPT (AdLib)** | `PY32VOX OPL2` (`0x388`–`0x389`) | [pdewacht/adlipt](https://github.com/pdewacht/adlipt/releases/latest) (`ADPATCH` for XT/286 or protected mode, `OPL2TEST`) |
| `5` **TNDLPT (Tandy 3-Voice)** | `PY32VOX TND` (`0x0C0`) | [pdewacht/tndlpt](https://github.com/pdewacht/tndlpt/releases/latest) |
| `6` **CMSLPT (Game Blaster)** | `PY32VOX CMS` (`0x220`–`0x22F`) | [pdewacht/cmslpt](https://github.com/pdewacht/cmslpt/releases/latest) |
| `7` **DreamBlaster S2P (GM MIDI)** | `PY32VOX MIDI` (UART `0x330`–`0x331`) | [pdewacht/softmpu](https://github.com/pdewacht/softmpu) (Intelligent mode), [pdewacht/s2ptools](https://github.com/pdewacht/s2ptools/releases/latest) (`S2PPATCH`) |
| `8` **Innovation SSI-2001 (SID)** | `PY32VOX SID` (`0x280`–`0x29F`, add `ENT` for `0x200`) | [dos/SIDTEST.COM](dos/SIDTEST.COM) hardware test |
| `9` **Covox Sound Master / Dual AY8930** | `PY32VOX AY` (`0x220`–`0x22F`) | [dos/SMTEST.COM](dos/SMTEST.COM) hardware test, classic `LPT-AY` players |

### Example DOS Sessions (`LPT1`)

```bat
REM AdLib / OPL2LPT
PY32VOX OPL2

REM Innovation SSI-2001 SID (add ENT for MicroProse The Entertainer)
PY32VOX SID 280 ENT
SIDTEST

REM Covox Sound Master (AY8930 + 8-bit DAC)
PY32VOX AY 220
SMTEST

REM General MIDI in UART mode (covers most GM games)
PY32VOX MIDI

REM General MIDI in Intelligent mode (using SoftMPU)
PY32VOX MIDI NOTSR
SOFTMPU.EXE /MPU:330 /OUTPUT:LPT1

REM Check status or unload the resident driver
PY32VOX STATUS
PY32VOX UNLOAD
```

Protected-mode games (such as *DOOM*) and 8086/286 PCs cannot use `EMM386` I/O trapping. For those setups, switch the hardware mode with `PY32VOX OPL2 NOTSR` or `PY32VOX MIDI NOTSR` and patch the game with `ADPATCH` or `S2PPATCH`.

## Measured Silicon Performance (48 MHz PY32F003F18P6TU)

The firmware attempts a 48 MHz overclock. [Puya specifies a maximum of 32 MHz](https://www.puyasemi.com/download_path/%E6%95%B0%E6%8D%AE%E6%89%8B%E5%86%8C/MCU%20%E5%BE%AE%E5%A4%84%E7%90%86%E5%99%A8/PY32F003_Datasheet_V1.10.pdf). On the test device (PID 0x0440), 480 million SysTick counts took 9.993 seconds against the host clock. If the PLL fails to lock, the firmware falls back to 24 MHz. High-load modes can then run out of audio samples.

The table shows isolated synthesis costs measured with TIM14. It excludes LPT input, command decoding and PWM interrupt overhead. The maximum synthesis rate is not the sustainable LPT write rate.

| Synth Workload | Cycles / Sample | Max Rate | CPU Load (Native Rate) |
| :--- | :---: | :---: | :---: |
| **TNDLPT** (4 voices + noise) | `195` | `246.1 kHz` | `19%` @ 48 kHz |
| **TNDLPT max** (div=1 DAC + ch2 noise) | `260` | `184.6 kHz` | `26%` @ 48 kHz |
| **CMSLPT** (12 voices + 2 noise + envelopes) | `507` | `94.6 kHz` | `50%` @ 48 kHz |
| **CMSLPT max** (12 tone+noise + max 3-bit env) | `567` | `84.6 kHz` | `56%` @ 48 kHz |
| **OPL2** (0 / 1 / 4 active FM channels) | `33` / `142` / `408` | `1454` / `338` / `117 kHz` | `2%` / `9%` / `27%` @ 32 kHz |
| **OPL2** (all 9 active FM channels) | `852` | `56.3 kHz` | **`56%`** @ 32 kHz |
| **S2P MIDI** (8 / 16 melodic voices) | `322` / `562` | `149.0` / `85.4 kHz` | `16%` / `28%` @ 24 kHz |
| **S2P MIDI** (16 melodic + 4 drums) | `1,033` | `46.4 kHz` | **`51%`** @ 24 kHz |
| **S2P MIDI** (all 24 melodic / 24 panned) | `802` / `982` | `59.8` / `48.8 kHz` | `40%` / `49%` @ 24 kHz |
| **Sound Master AY8930** (compat / expanded) | `524` / `643` | `91.6` / `74.6 kHz` | `34%` / `42%` @ 32 kHz |
| **Dual AY8930** (all 6 voices + noise + env) | `849` | `56.5 kHz` | **`56%`** @ 32 kHz |
| **SSI-2001 SID** (3 voices, sync + ring + noise) | `855` | `56.1 kHz` | `57%` @ 32 kHz |
| **SSI-2001 SID** (3 voices + 2x 6581 SVF `Q=15`) | `936` | `51.2 kHz` | **`62%`** @ 32 kHz |

See the [on-chip LPT load test](docs/LPT_STRESS.md) for input rates, short bursts and the first failures under sustained load.

### Release firmware footprint

- **Flash**: `42,868 B` (`65%` of 64 KB)
- **SRAM**: `6,708 B` (`.data` + `.ramfunc` = `4,848 B`, `.bss` = `1,860 B`, leaving `1,484 B` free for stack)

## Building and Flashing

### Requirements

- `arm-none-eabi-gcc`, `cmake` (>= 3.21), and `ninja`
- `nasm` (optional, only to rebuild DOS `.COM` binaries under `dos/`)
- Python 3 + `pyserial` (for `tools/py32_flash.py`)
- Any USB-UART adapter on `PA2` (TX) / `PA3` (RX) for ISP flashing

### Build

```bash
cmake --preset release
cmake --build --preset release
```

Output binary: `build/release/py32vox.bin`.

To rebuild the DOS driver from `dos/py32vox.asm` and `dos/py32vox/*.inc`:

```bash
nasm -f bin -I dos/ -Wall -Wno-reloc-abs-word -Werror -o dos/PY32VOX.COM dos/py32vox.asm
```

### Flashing over UART ISP

Disconnect the DB25 before flashing. J4 shares TX and RX with LPT data lines D2 and D3. Use one 5 V supply only. If J2 powers the board, leave the adapter's power lead disconnected and connect GND, TX, and RX. Use an adapter with a 5 V tolerant RX input.

1. Hold `PF4` (`BOOT0`) HIGH.
2. Reset the chip.
3. Run the flash script to write and check the firmware.

```bash
python tools/py32_flash.py COM4 build/release/py32vox.bin
```

The `bench` branch provides UART diagnostics. Build with `cmake --preset bench` and `cmake --build --preset bench`. Disconnect the DB25 before using the diagnostic firmware. It uses PA2/PA3 for UART and drives test pins during the load test.

At 115200 8N1, send `H` for pin and timer checks, `B` for isolated synthesis costs, or `L` for the timed LPT load sweep. The sweep combines timer-driven data on PA6 with DMA requests to EXTI. It exercises the firmware without a DOS host. It cannot check cable timing or input voltage margins. The OPL2 test temporarily drives UART TX low, so a terminal may receive a break.

For each 200 ms run, compare `sent` with `edges` and check `dropped`, `mismatch` and `underrun`. A count of 128 requests identifies a burst. Covox samples the bus directly without EXTI. DSS reports writes attempted while full in `DSSfull`. The generator ignores flow control. For OPL2 and MIDI, profile 1 repeats a value. Profile 2 alternates pitches or notes. AY profiles 1, 2 and 3 exercise single expanded, dual expanded and dual compatibility mode, respectively.

The Cortex-M0+ build uses Thumb-1 kernels for AY, CMS, MIDI, OPL2 and SID. The MIDI mixer and note search are in `py32/midi_kernel_m0.S`. The regression tests cover AY, CMS, MIDI and OPL2 pitch writes. Run `python3 tests/arm_kernels.py` on Linux or WSL with Arm GNU tools and Unicorn 2.1.4 to compare output and state with the C references.

Run `cc -std=c11 -O2 tests/midi_parser_test.c -o midi_parser_test && ./midi_parser_test` on the host to compare one million input bytes with the previous MIDI parser. The test includes running status, SysEx, system common and real-time messages.

## License and Credits

- Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru).
- Licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).
- Inspired by [picovox](https://github.com/picovox/picovox) (LPT protocol and `PCVX.COM` mode-switch specification).
- `py32/wf_rom.h` is the log-sine lookup table from **Nuked-OPL3-fast** (Nuke.YKT / Tony Gies, LGPL-2.1+).
- `py32/square_synth.c` is an integer port derived from Aaron Giles' BSD-3-clause `square.cpp` (DREAMM / PicoGUS).
- `py32/midi_synth.c` implements the 6-waveform General MIDI wavetable and drum synthesizer for DreamBlaster S2P (`SoftMPU` / `S2PPATCH`).
- `py32/ay_synth.c` implements a MAME-accurate Dual AY8930 synthesizer with 86Box-accurate Covox Sound Master stereo routing and 8-bit DAC support (`dos/py32vox.asm`).
- `py32/sid_tables.h` derives its 256-entry MOS 6581 combined waveform and cutoff tables from **reSID** (Dag Lem, GPL-2+).
