# py32vox

`py32vox` is a bare-metal DOS LPT audio card emulator for the **PY32F003F18P6TU** (TSSOP20 Pinout1, Cortex-M0+, 64 KB Flash, 8 KB SRAM).

The board uses a 5 V supply and connects directly to compatible LPT ports. Two hardware timers generate `96 kHz` stereo PWM audio with 1st-order noise shaping.

This branch contains the UART diagnostics, LPT load generator, and DOS test utilities (`dos/SIDTEST.COM`, `dos/SMTEST.COM`). Use [main](https://github.com/xrip/py32vox/tree/main) for the release build.

| Assembled | Exploded view |
| :---: | :---: |
| [![py32vox in its snap-fit case with the orange MODE button](case/hero.jpg)](https://xrip.github.io/py32vox/docs/viewer.html) | [![Lid, MODE button, populated PCB and tray](case/exploded.jpg)](https://xrip.github.io/py32vox/docs/viewer.html) |

**[Open the 3D viewer](https://xrip.github.io/py32vox/docs/viewer.html)** · **[Web Flasher](https://xrip.github.io/py32vox/docs/flasher.html)** · [Print the case](case/print.3mf) · [Assembly guide](case/README.md)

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

## Wiring Guide (PY32F003F18P6TU on TSSOP20-to-DIP20 Adapter)

![PY32F003F18P6TU LPT Wiring Diagram](PY32F003F18P6TU.png)

The firmware reads D0 through D7 from PA0 through PA7 in one GPIOA register read. It routes EXTI7 to PA7 or PB7 according to the selected mode.

### Adapter Pin-to-Pin Map (Top View, IC Side Up)

```text
                           TSSOP20 -> DIP20 ADAPTER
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
| **Two `330 Ohm` resistors to `#11` and `#12`** | The PCB uses R3 and R4 to connect PA14 to both status inputs. Check that the host accepts 5 V signals. |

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
2. **All-in-one DOS utility ([dos/PY32VOX.COM](dos/PY32VOX.COM))**: Sends the mode command without waiting for confirmation from the board. For modes 4 through 9, the utility can also load a resident driver. This requires a 386 or later PC with a supported memory manager.

```bat
PY32VOX [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
PY32VOX STATUS | UNLOAD | LIST | HELP
```

The aliases `TANDY`, `S2P`, `SSI`, `CSM` and `SM` also work. For a custom card port, use `PORTxxx` or a hexadecimal number. Examples include `PY32VOX SID 2A0 ENT` and `PY32VOX AY 240`.

On 8086 and 286 PCs, the utility sends the mode command and skips the resident driver (TSR). On a 386 or later PC, use `NOTSR` for native `*2LPT` software. The original [PicoVox utility](https://github.com/picovox/DOS/blob/master/modes/set.c) reads SELECT and ERROR to check the result. PY32VOX leaves DB25 pins 13 and 15 open, so that check is unreliable.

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
| `8` **Innovation SSI-2001 (SID)** | `PY32VOX SID` (`0x280`–`0x29F`, add `ENT` for `0x200`) | None (built into SSI-2001 games) |
| `9` **Covox Sound Master / Dual AY8930** | `PY32VOX AY` (`0x220`–`0x22F`) | Classic `LPT-AY` players |

### MT-32 program mapping

Mode 7 starts in General MIDI mode. The SysEx prefix `F0 41 xx 16 12` enables a table that maps subsequent MT-32 Program Change messages to approximate GM instruments. The default pitch bend range changes from 2 to 12 semitones on all channels. The firmware recognizes the prefix alone. It ignores the checksum and custom timbre data.

The GS prefix `F0 41 xx 42 12`, GM On (`F0 7E xx 09 01`), GM2 On (`F0 7E xx 09 03`) or an MPU reset command (`FF`) restores GM mapping and the 2-semitone default. Here `xx` is the device ID.

### Example DOS Sessions (`LPT1`)

```bat
REM AdLib / OPL2LPT
PY32VOX OPL2

REM Innovation SSI-2001 SID (add ENT for MicroProse The Entertainer)
PY32VOX SID 280 ENT

REM Covox Sound Master (AY8930 + 8-bit DAC)
PY32VOX AY 220

REM General MIDI in UART mode (covers most GM games)
PY32VOX MIDI

REM General MIDI in Intelligent mode (using SoftMPU)
PY32VOX MIDI NOTSR
SOFTMPU.EXE /MPU:330 /OUTPUT:LPT1

REM Check status or unload the resident driver
PY32VOX STATUS
PY32VOX UNLOAD
```

The TSR requires a 386 or later CPU. Some protected-mode games bypass its I/O traps. For those setups, switch the hardware mode with `PY32VOX OPL2 NOTSR` or `PY32VOX MIDI NOTSR` and patch the game with `ADPATCH` or `S2PPATCH`.

## Measured Silicon Performance (48 MHz PY32F003F18P6TU)

The firmware attempts a 48 MHz overclock. [Puya specifies a maximum of 32 MHz](https://www.puyasemi.com/download_path/%E6%95%B0%E6%8D%AE%E6%89%8B%E5%86%8C/MCU%20%E5%BE%AE%E5%A4%84%E7%90%86%E5%99%A8/PY32F003_Datasheet_V1.10.pdf). On the test device (PID 0x0440), 480 million SysTick counts took 9.993 seconds against the host clock. If the PLL fails to lock, the firmware falls back to 24 MHz. High-load modes can then run out of audio samples.

We measured isolated synthesis costs with TIM14 on the current diagnostic build (`128`-frame audio buffer, `48 MHz`). The table excludes LPT input, command decoding and PWM interrupt overhead. The maximum synthesis rate is not the sustainable LPT write rate.

| Synth Workload | Cycles / Sample | Max Rate | CPU Load (Native Rate) |
| :--- | :---: | :---: | :---: |
| **TNDLPT** (4 voices + noise) | `195` | `246.1 kHz` | `19%` @ 48 kHz |
| **TNDLPT max** (div=1 DAC + ch2 noise) | `260` | `184.6 kHz` | `26%` @ 48 kHz |
| **CMSLPT** (12 voices + 2 noise + envelopes) | `507` | `94.6 kHz` | `50%` @ 48 kHz |
| **CMSLPT max** (12 tone+noise + max 3-bit env) | `567` | `84.6 kHz` | `56%` @ 48 kHz |
| **OPL2** (0 / 1 / 4 active FM channels) | `33` / `141` / `404` | `1454` / `340` / `118 kHz` | `2%` / `9%` / `26%` @ 32 kHz |
| **OPL2** (all 9 active FM channels) | `843` | `56.9 kHz` | **`56%`** @ 32 kHz |
| **S2P MIDI** (8 / 16 melodic voices) | `294` / `537` | `163.2` / `89.3 kHz` | `14%` / `26%` @ 24 kHz |
| **S2P MIDI** (16 melodic + 4 drums) | `1,016` | `47.2 kHz` | **`50%`** @ 24 kHz |
| **S2P MIDI** (all 24 melodic / 24 panned) | `779` / `978` | `61.6` / `49.0 kHz` | `38%` / `48%` @ 24 kHz |
| **Sound Master AY8930** (compat / expanded) | `400` / `504` | `120.0` / `95.2 kHz` | `26%` / `33%` @ 32 kHz |
| **Dual AY8930** (all 6 voices + noise + env) | `653` | `73.5 kHz` | **`43%`** @ 32 kHz |
| **SSI-2001 SID** (3 voices, sync + ring + noise) | `758` | `63.3 kHz` | `50%` @ 32 kHz |
| **SSI-2001 SID** (3 voices + 2x 6581 SVF `Q=15`) | `857` | `56.0 kHz` | **`57%`** @ 32 kHz |

See the [on-chip LPT load test](docs/LPT_STRESS.md) for input rates, short bursts and the first failures under sustained load.

### Release firmware footprint on this branch (GCC 15.2.1)

- **Flash**: `43,548 B` (`66%` of 64 KB)
- **SRAM**: `7,308 B` (`.data` + `.ramfunc` = `5,192 B`, `.bss` = `2,116 B`, leaving `884 B` free for stack)

## Building and Flashing

### Requirements

- `arm-none-eabi-gcc`, `cmake` (>= 3.21), and `ninja`
- `nasm` (optional, only to rebuild DOS `.COM` binaries under `dos/`)
- Python 3 + `pyserial` (for `tools/py32_flash.py`)
- A 5 V compatible USB-UART adapter on `PA2` (TX) / `PA3` (RX) for ISP flashing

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

Disconnect the DB25 first. J4 shares PA2 and PA3 with D2 and D3. Use one 5 V supply. If J2 supplies power, leave the adapter power lead disconnected. Connect the grounds, PA2 to the adapter RX and PA3 to the adapter TX. The adapter RX must tolerate 5 V and its TX must supply at least 3.5 V for a logic high.

1. Back up any firmware you need to keep. Both flashers erase the entire flash.
2. Hold PF4 (BOOT0) high during reset. Release it after reset.
3. Open the [Web UART Flasher](https://xrip.github.io/py32vox/docs/flasher.html) in Chrome, Edge, or Opera to flash directly from the browser. Or run the Python CLI flasher below (replace `COM4` with your port).

```bash
python tools/py32_flash.py COM4 build/release/py32vox.bin
```

### UART echo test in SRAM

**Disconnect the DB25 for the entire test.** Use the [echo firmware from main](https://github.com/xrip/py32vox/tree/main#check-the-cable-and-board). The separate `bench` firmware below uses a different test console.

The probe calls functions in the release image on the chip. It needs the matching `py32vox.elf` and `py32vox.bin` from the same build. The script checks both files against flash before it loads the probe into SRAM. Flash stays unchanged.

#### Start the probe

1. Install Python, pyserial and Arm GNU tools.
2. Supply the board through VCC and GND. Connect the UART adapter. Never supply power through BOOT0.
3. Hold BOOT0 high during reset. Release BOOT0.
4. Open the `bench` worktree. Replace the release directory and COM port in the command below.
5. Run the first command once. Use the second command for each additional test.

```sh
python tools/uart_echo.py ../main/build/release COM4 --boot
python tools/uart_echo.py ../main/build/release COM4
```

The probe stays in SRAM until reset or power loss. It uses TIM3 to change the weak input pulls and read the ACK and BUSY pads. The first sweep tries the normal command. If the input pattern differs from `0x5EB`, the probe calls the echo function directly. The second sweep requests a UART break to drive D3 low.

| Result | Meaning |
| --- | --- |
| `PASS` | Both status pads returned all 48 samples. The inputs matched the requested levels. |
| `PARTIAL` | Both pads returned all 48 samples. The UART pins or the command pattern prevented a complete test. |
| `FAIL` | Check the reported input, return path or bridge. |

#### Check for a bridge between D0 and D7

1. Keep the DB25 disconnected. Start the probe without a jumper.
2. Check the counts for both directions.
3. Only while the SRAM probe runs, connect PA0 (U1 pin 19) to PA7 (U1 pin 6).
4. Repeat the second command. Check for `BRIDGE`.
5. Disconnect the jumper. Repeat the second command.
6. Reset with BOOT0 low to start the release firmware. Disconnect the UART adapter before you connect the LPT host.

Both pins stay in input mode. The probe checks whether each pin follows the other in 16 trials per direction.

| Test on one PY32 at 48 MHz | D0 to D7 | D7 to D0 | ACK and BUSY, each |
| --- | ---: | ---: | ---: |
| Open pins | 0/16 | 0/16 | 48/48 |
| Jumper between PA0 and PA7 | 16/16 | 16/16 | 48/48 |
| Open pins after the test | 0/16 | 0/16 | 48/48 |

D2 and D3 stayed high with the UART adapter connected. The chip read `0x5EF` instead of `0x5EB`. The probe called the echo function directly. The open-pin runs gave `PARTIAL`. The jumper caused the expected `FAIL`.

The test cannot check external wiring, the status resistors, DOS timing or analog sound. Use the [DOS cable test](https://github.com/xrip/py32vox/tree/main#check-the-cable-and-board) for the physical connection.

### UART diagnostics

Keep the DB25 disconnected. This firmware uses PA2 and PA3 for UART and drives test pins. Build and flash it with the following commands after you enter the bootloader.

```bash
cmake --preset bench
cmake --build --preset bench
python tools/py32_flash.py COM4 build/bench/py32vox.bin
```

With GCC 15.2.1 the diagnostic image uses 56,564 B of flash and 7,532 B of SRAM. This leaves 660 B for the stack. See [docs/LPT_STRESS.md](docs/LPT_STRESS.md) for the recorded load tests and limits.

At 115200 8N1, send `H` for pin and timer checks, `B` for isolated synthesis costs, or `L` for the timed LPT load sweep. The sweep combines timer-driven data on PA6 with DMA requests to EXTI. It exercises the firmware without a DOS host. It cannot check cable timing or input voltage margins. The OPL2 test temporarily drives UART TX low, so a terminal may receive a break.

For each 200 ms run, compare `sent` with `edges` and check `dropped`, `mismatch` and `underrun`. A count of 128 requests identifies a burst. Covox samples the bus directly without EXTI. DSS reports writes attempted while full in `DSSfull`. The generator ignores flow control. For OPL2 and MIDI, profile 1 repeats a value. Profile 2 alternates pitches or notes. AY profiles 1, 2 and 3 exercise single expanded, dual expanded and dual compatibility mode, respectively.

The Cortex-M0+ build uses Thumb-1 kernels for AY, CMS, MIDI, OPL2 and SID. The MIDI mixer and note search are in `py32/midi_kernel_m0.S`. The regression tests cover AY, CMS, MIDI and OPL2 pitch writes. Run `python3 tests/arm_kernels.py` on Linux or WSL with Arm GNU tools and Unicorn 2.1.4 to compare output and state with the C references.

Run `cc -std=c11 -O2 tests/midi_parser_test.c -o midi_parser_test && ./midi_parser_test` on the host to compare one million input bytes with a reference parser. Separate assertions check MT-32 mapping, GS and GM mode changes, pitch bend defaults and MPU reset.

## License and Credits

- Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru).
- Licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).
- Inspired by [picovox](https://github.com/picovox/picovox) (LPT protocol, multi-device architecture, and `PCVX.COM` mode-switch specification) and the [Serdaco](https://www.serdashop.com/) parallel-port audio ecosystem (`OPL2LPT`, `TNDLPT`, `CMSLPT`, `DreamBlaster S2P`).
- `py32/wf_rom.h` uses the log-sine lookup table from [Nuked-OPL3-fast](https://github.com/tgies/Nuked-OPL3-fast) (Tony Gies, derived from [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) by Nuke.YKT, LGPL-2.1+).
- `py32/square_synth.c` is an integer port derived from Aaron Giles' BSD-3-clause `square.cpp` ([DREAMM](https://aarongiles.com/dreamm/) / [PicoGUS](https://github.com/polpo/picogus) by Ian Scott), checked against [MAME](https://github.com/mamedev/mame) (`sn76496.cpp`, `saa1099.cpp`).
- `py32/ay_synth.c` implements a Dual AY8930 synthesizer using [MAME](https://github.com/mamedev/mame) (`ay8910.cpp`) timing and duty tables, and [86Box](https://github.com/86Box/86Box) Covox Sound Master `R14`/`R15` stereo routing and 8-bit DAC behavior.
- `py32/sid_tables.h` derives its 256-entry MOS 6581 combined waveform and cutoff tables from [reSID](https://github.com/daglem/reSID) (Dag Lem, GPL-2+).
- `py32/midi_synth.c` implements a 6-waveform General MIDI wavetable and drum synth with MT-32 preset remapping for DreamBlaster S2P. It works with Peter De Wachter's [softmpu](https://github.com/pdewacht/softmpu) (fork of [bjt42/softmpu](https://github.com/bjt42/softmpu)) and [s2ptools](https://github.com/pdewacht/s2ptools).
- `dos/py32vox.asm` draws on EMM386/QEMM I/O virtualization patterns from Peter De Wachter's [adlipt](https://github.com/pdewacht/adlipt), [tndlpt](https://github.com/pdewacht/tndlpt), and [cmslpt](https://github.com/pdewacht/cmslpt).
- `py32/py32f003_regs.h` uses register layouts checked against `py32f003x8.h` from [IOsetting/py32f0-template](https://github.com/IOsetting/py32f0-template).
- PCB, enclosure, viewer, and test tooling use [KiCad](https://www.kicad.org/), [InteractiveHtmlBom](https://github.com/openscopeproject/InteractiveHtmlBom), [CadQuery](https://github.com/CadQuery/cadquery), [Three.js](https://threejs.org/), and [Unicorn Engine](https://www.unicorn-engine.org/).
