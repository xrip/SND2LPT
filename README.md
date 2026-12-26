# SND2LPT

English · [Русский](README.ru.md)

SND2LPT is a stereo sound card for the DOS and Windows 3.1/95/98 parallel port. Use [SND2LPT.COM](dos/SND2LPT.COM) in DOS or the [Windows driver kit](win/README.md) in Windows to select a sound mode.

PY32 and CH32 share the 41.5 × 39 mm PCB (**install only one MCU on that board**). RP2040 uses a separate 65 × 42 mm board with a YD-RP2040 module and either a GY-PCM5102 I2S DAC module or a stereo PWM RC filter (shared `GP26`/`GP27` pins). PY32 and RP2040 support all ten modes in one image. CH32 uses three separate firmware editions.

[Gerbers and drill files](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Gerbers.zip) · [KiCad project](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-KiCad.zip) · [DOS utility and firmware](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip) · [All downloads](https://github.com/xrip/SND2LPT/releases/tag/SND2LPT)

| PY32F003F18P6TU · U1 on the front | CH32V003F4P6 · U2 on the back | RP2040 · YD-RP2040 + GY-PCM5102 / PWM |
| --- | --- | --- |
| [![Front with U1](docs/renders/top.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=py32) | [![Back with U2](docs/renders/bottom.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=ch32) | [![RP2040 board](pcb/rp2040/board.png)](pcb/rp2040/README.md) |
| [Install PY32 firmware via UART](#install-py32-firmware) | [Install CH32 firmware via SWIO](#install-ch32-firmware) | [Install RP2040 firmware via USB](#install-rp2040-firmware) |
| [PY32 to DB25 wiring diagram](docs/wiring-py32.svg) | [CH32 to DB25 wiring diagram](docs/wiring-ch32.svg) | [RP2040 PCB assembly](pcb/rp2040/README.md) |

[3D viewer and interactive BOM](https://xrip.github.io/SND2LPT/docs/viewer.html) · [Parts list](docs/bom.csv) · [PY32/CH32 PCB](pcb/README.md) · [RP2040 PCB](pcb/rp2040/README.md) · [Windows 3.1/95/98 drivers](win/README.md) · [Schematic](docs/schematic.pdf) · [Pin map](docs/pinout.svg) · [PY32/CH32 case](case/README.md) · [RP2040 case](case/rp2040/README.md)

## Start here

1. Assemble the [41.5 × 39 mm PY32/CH32 PCB](pcb/README.md), follow the [DIY wiring guide](pcb/README.md#diy-wiring), or assemble the [65 × 42 mm RP2040 PCB](pcb/rp2040/README.md).
2. Install the firmware. Use a [UART adapter for PY32](#install-py32-firmware), [WCH-LinkE for CH32](#install-ch32-firmware), or [USB BOOTSEL for RP2040](#install-rp2040-firmware).
3. Disconnect the programmer. Connect the DB25 to a compatible LPT port. Supply 5 V through J2 (PY32/CH32) or the YD-RP2040 USB-C port (RP2040).
4. Connect J3 (PY32/CH32), the GY-PCM5102 jack (RP2040 I2S), or J2 (RP2040 PWM) to powered speakers or a line input. Start at low volume.
5. In DOS, copy [SND2LPT.COM](dos/SND2LPT.COM) to the PC and run `SND2LPT LIST`. In Windows 3.1/95/98, install the [Windows driver kit](win/README.md).
6. Select a [sound mode](#sound-modes) that your firmware supports. For example, run `SND2LPT COVOX` for LPT1.

If you used the previous DOS driver, unload it with the old utility or restart DOS first. The new utility uses a different resident driver ID.

The board connects directly to the host. Check the host output levels and the voltage tolerance of its status inputs. At a 5 V supply, the PY32 requires at least 3.5 V for a logic high. Use level conversion if necessary. The prototype still needs physical checks for LPT timing, audio noise and case fit.

## Sound modes

An unsupported request leaves CH32 in its previous mode. The DOS utility sends mode requests and does not wait for confirmation.

| ID | DOS command | Device | PY32 (48 MHz) | CH32 edition and rate | RP2040 (96 kHz I2S / PWM) |
| --- | --- | --- | --- | --- | --- |
| 0 | `SND2LPT COVOX` | Covox Speech Thing | 96 kHz | All · 96 kHz | 96 kHz |
| 1 | `SND2LPT STEREO` | Stereo-On-1 | 96 kHz | All · 96 kHz | 96 kHz |
| 2 | `SND2LPT FTL` | FTL Sound Adapter | 96 kHz | All · 96 kHz | 96 kHz |
| 3 | `SND2LPT DSS` | Disney Sound Source | 7 kHz | All · 7 kHz | 7 kHz |
| 4 | `SND2LPT OPL2` | AdLib / OPL2LPT | 32 kHz | OPL2 · 24 kHz | 32 kHz |
| 5 | `SND2LPT TND` | Tandy 3-Voice | 48 kHz | PSG · 48 kHz | 48 kHz |
| 6 | `SND2LPT CMS` | Game Blaster (CMS) | 48 kHz | PSG · 48 kHz | 48 kHz |
| 7 | `SND2LPT MIDI` | General MIDI | 24 kHz | MIDI · 24 kHz | 24 kHz |
| 8 | `SND2LPT SID` | Innovation SSI-2001 | 32 kHz | Unavailable | 32 kHz |
| 9 | `SND2LPT AY` | Covox Sound Master / dual AY8930 | 32 kHz | PSG · 32 kHz | 32 kHz |

PY32 and CH32 rates assume a 48 MHz clock. RP2040 runs at 153.6 MHz and repeats each synth sample to a fixed 96 kHz I2S or stereo PWM output stream. PY32 and RP2040 include all ten modes in one image, start in OPL2 mode, and drive ACK, BUSY, and PE. CH32 starts in Tandy, OPL2, or MIDI mode according to the edition and drives ACK only. Select Stereo-On-1 and FTL manually on CH32.

> [!NOTE]
> The CH32V003F4P6 has 16 KiB of application flash and 2 KiB of SRAM. Because of this memory limit, CH32 firmware splits into three editions: `CH32PSG.BIN`, `CH32OPL2.BIN` and `CH32MIDI.BIN`. All three editions include the four DAC modes. None includes SID. You can change editions with WCH-LinkE or from DOS with the VOXF loader.

See the [DOS guide](dos/README.md) for port trapping, diagnostics, MIDI mapping and examples. See the [Windows 3.1/95/98 driver kit](win/README.md) for VxD, MMSYSTEM MIDI/Wave, and tray switcher setup.

## Install PY32 firmware

Use [SND2LPT.BIN](docs/firmware/SND2LPT.BIN) with the [PY32 web flasher](https://xrip.github.io/SND2LPT/docs/flasher.html) or Python 3 with pyserial. The flasher erases the application flash. First, save any existing firmware that you want to keep.

**Disconnect the DB25 first.** The UART uses LPT data lines D2 and D3. The adapter RX input must tolerate 5 V. Its TX output must supply at least 3.5 V for a logic high.

1. Disconnect power. Leave the adapter power lead disconnected.
2. Connect the adapter to [J4](pcb/README.md#programming-and-recovery). Connect ground to pin 4, RX to pin 1 and TX to pin 2.
3. Connect J4 pin 6 to pin 3. Supply 5 V through J2.
4. After reset, disconnect the link.
5. Use the web flasher or run this command. Replace COM4 with your port.

```sh
python tools/py32_flash.py COM4 docs/firmware/SND2LPT.BIN
```

The firmware attempts a 48 MHz overclock. [Puya specifies a maximum of 32 MHz](https://www.puyasemi.com/download_path/%E6%95%B0%E6%8D%AE%E6%89%8B%E5%86%8C/MCU%20%E5%BE%AE%E5%A4%84%E7%90%86%E5%99%A8/PY32F003_Datasheet_V1.10.pdf). If the PLL fails to lock, the firmware uses 24 MHz. High loads can then cause audio underruns.

## Install CH32 firmware

Use a **WCH-LinkE** programmer in RISC-V mode and [minichlink](https://github.com/cnlohr/ch32fun/tree/master/minichlink). The PY32 web flasher cannot program the CH32V003.

1. Extract [SND2LPT-DOS.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip) on the programming PC. Open a terminal in that directory. In a source checkout, use `docs/firmware`.
2. On Windows, put [minichlink.exe](https://github.com/cnlohr/ch32fun/blob/master/minichlink/minichlink.exe) and [libusb-1.0.dll](https://github.com/cnlohr/ch32fun/blob/master/minichlink/libusb-1.0.dll) in that directory. Use Command Prompt.
3. Disconnect the DB25 and power. Find the square pad at [J4](pcb/README.md#programming-and-recovery) pin 1.
4. Connect WCH-LinkE **GND to J4 pin 4** and **SWIO to J4 pin 5**. Leave pins 1, 2, 3 and 6 open.
5. Supply 5 V through J2. Run `minichlink -i`. Stop if the programmer does not detect a CH32V003.
6. To enable later DOS updates, install the optional VOXF loader below. Skip this step if you always use WCH-LinkE.
7. Run **one** command from the table. It replaces the application at `0x08000000` and restarts the MCU.

| Sound modes in addition to the four DAC modes | WCH-LinkE command |
| --- | --- |
| Tandy, Game Blaster and dual AY | `minichlink -w CH32PSG.BIN flash -b` |
| AdLib OPL2 | `minichlink -w CH32OPL2.BIN flash -b` |
| General MIDI | `minichlink -w CH32MIDI.BIN flash -b` |

Check for `Image written.` and no errors. Disconnect power and WCH-LinkE. Connect the DB25. Supply 5 V through J2. Test playback in a [supported mode](#sound-modes).

For CH32 pin numbers, use the [pin map](docs/pinout.svg) and the [WCH package drawing](https://akizukidenshi.com/goodsaffix/CH32V003.pdf#page=12). VSS is pin 7, STROBE is pin 8, VDD is pin 9 and ACK is PA1. Data bits D0 through D7 use pins 10 through 17. For wiring checks, run `SND2LPT PINS` in the [DOS guide](dos/README.md#check-the-connection).

<details>
<summary>Optional VOXF loader (for DOS updates on CH32)</summary>

Install this loader only if you want to update the application from DOS. **This procedure replaces the factory loader** in the [1,920-byte boot region](https://github.com/cnlohr/ch32fun/blob/master/minichlink/chips.c#L2-L19) at `0x1FFFF000`.

Keep the DB25 disconnected and WCH-LinkE connected. Use the same terminal and directory as for the application. Stop if any command fails.

1. Download [CH32BOOT.BIN](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/CH32BOOT.BIN) separately. Put it next to the application files.
2. Save a backup of the factory loader. Use a new filename if `original-boot.bin` already exists.

```sh
minichlink -r original-boot.bin bootloader 1920
```

3. Check that the backup contains exactly 1,920 bytes. Save a copy in a separate location.
4. Write VOXF to the boot region. Use the [minichlink](https://github.com/cnlohr/ch32fun/tree/master/minichlink) destination `bootloader` for this file.

```sh
minichlink -w CH32BOOT.BIN bootloader
```

5. Read `bootloader` for the exact byte length of `CH32BOOT.BIN`. Compare the two files. In Windows Command Prompt, run these commands.

```bat
for %I in (CH32BOOT.BIN) do minichlink -r check-boot.bin bootloader %~zI
fc.exe /b CH32BOOT.BIN check-boot.bin
```

6. If the files match, return to [step 7](#install-ch32-firmware). Write one application to `flash`. The loader alone cannot play sound.

</details>

## Install RP2040 firmware

Use `RP2040.uf2` (I2S `GY-PCM5102` variant) or `RP2040_PWM.uf2` (stereo PWM variant) with the **YD-RP2040** module on the [RP2040 PCB](pcb/rp2040/README.md). No external programmer is required.

1. Hold the `BOOT` button on the YD-RP2040 module.
2. Connect the USB-C port of the module to your PC.
3. Release `BOOT` after the USB mass-storage drive appears.
4. Copy `RP2040.uf2` (I2S) or `RP2040_PWM.uf2` (PWM) to that drive. The board restarts into OPL2 mode.
5. Connect the DB25 to a compatible LPT port. Connect the GY-PCM5102 jack (I2S) or `J2` (PWM) to powered speakers or a line input.

The RP2040 board connects DB25 directly to digital pins `GP1`–`GP17` (without a level shifter). Both audio variants share `GP26` (`I2S_DATA` / `PWM_L`) and `GP27` (`I2S_BCLK` / `PWM_R`), and I2S adds `GP28` (`I2S_LRCLK`). Populate only one variant on the board. See the [RP2040 PCB guide](pcb/rp2040/README.md) for assembly details and pin mapping.

## Update firmware from DOS

Update an existing application over LPT **when you have no programmer**. A blank MCU needs [UART](#install-py32-firmware), [SWIO](#install-ch32-firmware), or [USB BOOTSEL](#install-rp2040-firmware) first.

<details>
<summary>DOS update steps, commands and recovery</summary>

- **PY32** requires an application with the LPT updater.
- **CH32** requires the VOXF loader and an application that can start it. Install VOXF via SWIO in [Install CH32 firmware](#install-ch32-firmware) first.
- **RP2040** includes the RAM-staged VOXF updater in its application. It accepts images up to 64 KiB and returns to the installed firmware after 5 seconds if a transfer stops.

1. Stop playback. Disconnect the programmer. Leave BOOT open.
2. Connect the DB25. Supply 5 V through J2 (PY32/CH32) or USB-C (RP2040).
3. Copy `SND2LPT.COM` and one application image to the same DOS directory.
4. Run the command for your application. Keep power and the cable connected until the command finishes.

| Application | Command for LPT1 |
| --- | --- |
| PY32 · all modes | `SND2LPT FLASH SND2LPT.BIN` |
| CH32 · PSG | `SND2LPT FLASH CH32PSG.BIN` |
| CH32 · OPL2 | `SND2LPT FLASH CH32OPL2.BIN` |
| CH32 · MIDI | `SND2LPT FLASH CH32MIDI.BIN` |
| RP2040 · I2S (all modes) | `SND2LPT FLASH RP2040.BIN` |
| RP2040 · PWM (all modes) | `SND2LPT FLASH RP2040_PWM.BIN` |

For another port, put the port before `FLASH`. For example, use `SND2LPT LPT2 FLASH CH32MIDI.BIN`.

The utility unloads the resident driver. After the restart, select the sound mode again. Check playback.

**If the update fails**, keep power connected. Check the [error message](dos/README.md#firmware-updates). Retry while the loader responds. If the loader does not respond, disconnect the DB25. Then use UART (PY32), WCH-LinkE (CH32), or USB BOOTSEL (RP2040).

On CH32, the active application starts VOXF, and VOXF checks PA2 at startup. A link from J4 pin 6 to pin 4 keeps VOXF active **only if VOXF starts**. This link cannot start VOXF. Leave pin 6 open for normal use.

The DOS utility sent PY32, CH32, and RP2040 images to simulated loaders and passed a DOSBox-X test with the emulated RP2040. Updates through a physical parallel port on a DOS PC still need a test.

</details>

## Build and test

Build firmware with CMake 3.21 or later, Ninja, and Arm or RISC-V GCC (plus Pico SDK for RP2040). Build the DOS utility with NASM. Build the Windows driver kit with Open Watcom 2.0. Run the [host tests](tests/README.md).

<details>
<summary>Build commands and image sizes</summary>

Install Arm GNU tools for PY32 and RP2040 (plus Pico SDK with `PICO_SDK_PATH` set for RP2040), or xPack RISC-V GCC for CH32. Run the commands from the repository root.

```sh
cmake --preset release
cmake --build --preset release
```

For CH32 or RP2040, replace `release` in both commands with the preset in the table. Each target has a separate build directory.

| Preset | Output | Image bytes | Static SRAM bytes | SRAM left for stack |
| --- | --- | ---: | ---: | ---: |
| `release` | `build/release/SND2LPT.bin` | 45,508 | 7,228 | 964 |
| `rp2040` | `build/rp2040/rp2040/RP2040.uf2`, `RP2040.bin` | 52,424 | — | 264 KiB SRAM |
| `rp2040-pwm` | `build/rp2040-pwm/rp2040/RP2040_PWM.uf2`, `RP2040_PWM.bin` | 52,412 | — | 264 KiB SRAM |
| `ch32-psg` | `build/ch32-psg/CH32PSG.bin` | 12,416 | 1,308 | 740 |
| `ch32-opl2` | `build/ch32-opl2/CH32OPL2.bin` | 11,496 | 1,640 | 408 |
| `ch32-midi` | `build/ch32-midi/CH32MIDI.bin` | 14,708 | 1,460 | 588 |
| `ch32-boot` | `build/ch32-boot/CH32BOOT.bin` | 1,032 | 0 | Separate boot stack |

PY32 and CH32 sizes use Arm GCC 15.2.1 and RISC-V GCC 15.2.0. The `rp2040` and `rp2040-pwm` builds copy code and data into RAM (`copy_to_ram`) so LPT flash updates can erase flash safely. The CH32 loader uses a separate 1,920-byte boot region. The application images use the main flash.

Build the DOS utility with NASM.

```sh
nasm -f bin -I dos/ -Wall -Wno-reloc-abs-word -Werror -o dos/SND2LPT.COM dos/snd2lpt.asm
```

Build and check the Windows 3.1/95/98 driver kit on Windows with Open Watcom 2.0 (default `E:\WATCOM`) and Python 3.

```powershell
pwsh -File win\build.ps1
python win\tests\check_binaries.py build\win
```

</details>

## Performance

The table below compares synthesis load at 48 MHz on one test chip per MCU for PY32 and CH32. PY32 figures exclude PWM interrupt overhead. CH32 figures include approximately 85 cycles per PWM interrupt. RP2040 runs the same Cortex-M0+ assembly kernels from RAM at 153.6 MHz with PIO bus capture and DMA I2S or PWM output. For sustained and burst LPT load sweeps on PY32 and CH32, see [LPT load measurements](docs/LPT_STRESS.md).

| Mode | Workload | PY32 (synth only) | CH32 (synth + PWM ISR) |
| --- | --- | --- | --- |
| Tandy (`TNDLPT`) | 4 voices / max | `19%` / `26%` @ 48 kHz | `19.4%` / `22.3%` @ 48 kHz |
| Game Blaster (`CMSLPT`) | 12 voices + env / max | `50%` / `56%` @ 48 kHz | `65.4%` / `84.1%` @ 48 kHz |
| AdLib (`OPL2`) | 9 FM channels | `56%` @ 32 kHz | `56.0%` / `69.3%` @ 24 kHz |
| General MIDI (`S2P`) | 24 melodic, panned | `48%` @ 24 kHz | `84.1%` @ 24 kHz |
| General MIDI (`S2P`) | Melodic + 4 drums | `50%` @ 24 kHz (16m+4d) | `68.1%` / `94.4%` @ 24 kHz (16v / 24v) |
| Dual AY (`AY8930`) | 6 voices (compat / exp) | `43%` @ 32 kHz (all 6) | `58.8%` / `94.8%` @ 32 kHz |
| SID (`SSI-2001`) | 3 voices + 2x SVF `Q=15` | `57%` @ 32 kHz | Unavailable |

<details>
<summary>Full synthesis tables (PY32 and CH32)</summary>

### PY32F003F18P6TU synthesis cost

TIM14 measured synthesis on one PY32F003F18P6TU at approximately 48 MHz without LPT input, command decoding or PWM interrupt overhead. The maximum rate assumes that the CPU only renders audio.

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

### CH32V003F4P6 synthesis cost

These results came from one CH32V003F4P6 test device at 48 MHz with one flash wait state. The build used GCC 15.2.0 at `-O2`. The maximum rate comes from the isolated synthesis cost. The load estimate includes approximately 85 cycles per PWM interrupt.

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

</details>

## View the assembly

Open [the PCB viewer](https://xrip.github.io/SND2LPT/docs/viewer.html). For offline use, open `docs/viewer.html` from a local copy of the repository. Select the MCU in the header.

Select **PCB only** to see the populated side. Select a part in the BOM to highlight it. Click a component in 3D to find its row. Press Escape to clear the selection.

## License and Credits

- Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru).
- Licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).
- SND2LPT uses ideas from [picovox](https://github.com/picovox/picovox) (LPT protocol, multi-device architecture, and `PCVX.COM` mode-switch specification) and the [Serdaco](https://www.serdashop.com/) parallel-port audio ecosystem (`OPL2LPT`, `TNDLPT`, `CMSLPT`, `DreamBlaster S2P`).
- The OPL2 synthesizer uses the log-sine lookup table from [Nuked-OPL3-fast](https://github.com/tgies/Nuked-OPL3-fast) (Tony Gies, derived from [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) by Nuke.YKT, LGPL-2.1+).
- The Tandy and CMS synthesizers derive from Aaron Giles' BSD-3-clause `square.cpp` ([DREAMM](https://aarongiles.com/dreamm/) / [PicoGUS](https://github.com/polpo/picogus) by Ian Scott), checked against [MAME](https://github.com/mamedev/mame) (`sn76496.cpp`, `saa1099.cpp`).
- The Dual AY8930 synthesizer uses timing and duty tables from [MAME](https://github.com/mamedev/mame) (`ay8910.cpp`). Its `R14`/`R15` stereo routing and 8-bit DAC behavior for the Covox Sound Master follow [86Box](https://github.com/86Box/86Box).
- The SID synthesizer derives its 256-entry waveform and cutoff tables for the MOS 6581 from [reSID](https://github.com/daglem/reSID) (Dag Lem, GPL-2+).
- The General MIDI synthesizer uses sine synthesis based on [embedded-midi-synth](https://github.com/xrip/embedded-midi-synth), with six wavetables, drums, and MT-32 preset remapping for DreamBlaster S2P. It works with Peter De Wachter's [softmpu](https://github.com/pdewacht/softmpu) (fork of [bjt42/softmpu](https://github.com/bjt42/softmpu)) and [s2ptools](https://github.com/pdewacht/s2ptools).
- The DOS utility uses I/O virtualization patterns for EMM386 and QEMM from Peter De Wachter's [adlipt](https://github.com/pdewacht/adlipt), [tndlpt](https://github.com/pdewacht/tndlpt), and [cmslpt](https://github.com/pdewacht/cmslpt).
- The PY32 register definitions use layouts checked against `py32f003x8.h` from [IOsetting/py32f0-template](https://github.com/IOsetting/py32f0-template).
- The PCB, case, viewer, Windows driver kit, and test tools use [KiCad](https://www.kicad.org/), [InteractiveHtmlBom](https://github.com/openscopeproject/InteractiveHtmlBom), [CadQuery](https://github.com/CadQuery/cadquery), [Three.js](https://threejs.org/), [Unicorn Engine](https://www.unicorn-engine.org/), the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), [rp2040js](https://github.com/wokwi/rp2040js), and [Open Watcom 2.0](https://github.com/open-watcom/open-watcom-v2).
