# SND2LPT

English · [Русский](README.ru.md)

## Roland MT-32 and CM-32L over LPT

**Play MT-32 music on a DOS PC with no free ISA slot.** One [RP2040 board](pcb/rp2040/README.md) emulates both Roland sound modules.
The game writes to the usual MPU-401 port at `330h`. The driver sends MIDI through the parallel port.
The RP2040 synthesizes the music and adds reverb. Connect powered speakers to the board.

[Roland firmware kit](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Roland.zip) · [DOS utility](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT.COM) · [Windows drivers](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Windows.zip) · [Setup](#install-rp2040-firmware) · [All sound modes](#sound-modes)

**Try Day of the Tentacle in DOS.** Install the [Roland firmware](#install-rp2040-firmware) and a [supported memory manager](dos/README.md#resident-driver).
Copy [SND2LPT.COM](dos/SND2LPT.COM) to the game directory. Run these commands there.

```bat
SND2LPT MT32
TENTACLE.EXE r330
```

In our DOSBox-X capture of the opening, the game wrote to 32 patch slots and uploaded a **246-byte custom timbre** via Roland SysEx.
The [LA32 engine](rp2040/roland/README.md#sound-and-compatibility) uses the game’s instrument definitions. It combines PCM samples and synthesized waveforms in **32 kHz stereo**.

- **Two models, one image.** The board starts in CM-32L mode. Use `SND2LPT MT32` or `SND2LPT CM32L` to switch without reflashing.
- **DOS.** [SND2LPT.COM](dos/README.md#mpu-401-playback) handles UART and intelligent MPU-401 playback. Try it before you install a separate MPU driver.
- **Windows 3.1/95/98.** Select MT-32 (11) or CM-32L (12) in the [Windows driver](win/README.md). Use that driver for DOS games under Windows. Leave the DOS TSR unloaded.

## Boards and downloads

SND2LPT is a stereo sound card for DOS and Windows. Choose the board for the [devices you want to emulate](#sound-modes).

The **RP2040** board measures 65 × 42 mm and uses a YD-RP2040 module.
Choose the dedicated Roland firmware or a multi-device build with OPL3 and General MIDI.

**PY32 and CH32** share a 41.5 × 39 mm PCB. Install only one MCU on that board.
PY32 supports ten modes. CH32 uses three firmware editions.

[DOS utility and firmware](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip) · [RP2040 application updates](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-RP2040.zip) · [All downloads](https://github.com/xrip/SND2LPT/releases/tag/SND2LPT)

- **RP2040** · [Gerbers and drills](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-RP2040-Gerbers.zip) · [KiCad](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-RP2040-KiCad.zip) · [3MF case](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-RP2040.3mf)
- **PY32 / CH32** · [Gerbers and drills](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Gerbers.zip) · [KiCad](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-KiCad.zip) · [3MF case](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT.3mf)

| RP2040 · YD-RP2040 + GY-PCM5102 / PWM | PY32F003F18P6TU · U1 on the front | CH32V003F4P6 · U2 on the back |
| --- | --- | --- |
| [![RP2040 board](pcb/rp2040/board.png)](pcb/rp2040/README.md) | [![Front with U1](docs/renders/top.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=py32) | [![Back with U2](docs/renders/bottom.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=ch32) |
| [Install RP2040 firmware via USB](#install-rp2040-firmware) | [Install PY32 firmware via UART](#install-py32-firmware) | [Install CH32 firmware via SWIO](#install-ch32-firmware) |
| [RP2040 PCB assembly](pcb/rp2040/README.md) | [PY32 to DB25 wiring diagram](docs/wiring-py32.svg) | [CH32 to DB25 wiring diagram](docs/wiring-ch32.svg) |

[3D viewer and interactive BOM](https://xrip.github.io/SND2LPT/docs/viewer.html) · [Parts list](docs/bom.csv) · [PY32/CH32 PCB](pcb/README.md) · [RP2040 PCB](pcb/rp2040/README.md) · [Windows 3.1/95/98 drivers](win/README.md) · [Schematic](docs/schematic.pdf) · [Pin map](docs/pinout.svg) · [PY32/CH32 case](case/README.md) · [RP2040 case](case/rp2040/README.md)

## Start here

1. Assemble the [PY32/CH32 PCB](pcb/README.md) or the [RP2040 PCB](pcb/rp2040/README.md). For a build without a PCB, use the [DIY wiring guide](pcb/README.md#diy-wiring).
2. For a blank board, install the firmware first. Use a [UART adapter for PY32](#install-py32-firmware), [WCH-LinkE for CH32](#install-ch32-firmware), or [USB BOOTSEL for RP2040](#install-rp2040-firmware).
3. Disconnect the programmer. Connect the DB25 to a compatible LPT port. Supply 5 V through J2 (PY32/CH32) or the YD-RP2040 USB-C port (RP2040).
4. Connect J3 (PY32/CH32), the GY-PCM5102 jack (RP2040 I2S), or J2 (RP2040 PWM) to powered speakers or a line input. Start at low volume.
5. In DOS, copy [SND2LPT.COM](dos/SND2LPT.COM) to the PC. Run `SND2LPT LIST`. In Windows 3.1/95/98, install the [Windows driver kit](win/README.md).
6. Select a [sound mode](#sound-modes) for your firmware. For Roland, run `SND2LPT MT32` or `SND2LPT CM32L`. For a Covox test on a multi-device board, run `SND2LPT COVOX`.

> [!IMPORTANT]
> **Use matching drivers and firmware.** If the board runs SND2LPT, you can update it over LPT.
> In DOS, use [`SND2LPT FLASH`](#update-firmware-from-dos). In Windows 95 or 98, use [Update firmware](win/README.md#update-firmware).
> The updater and the pin test work even when the driver cannot read the mode list.

Unload an older DOS driver with its own utility or restart DOS before you install this version.

The board connects directly to the host. Check the host output levels and the voltage tolerance of its status inputs. At a 5 V supply, the PY32 requires at least 3.5 V for a logic high. Use level conversion if necessary. The prototype still needs physical checks for LPT timing, audio noise and case fit.

## Sound modes

`SND2LPT LIST` asks the board which modes the installed firmware supports.
DOS marks the other modes with `[requires different firmware]` or `[requires another chip]`.
Windows disables unavailable modes. Open **Status / Test pins** to check the wiring.
The table below covers all firmware editions.

| ID | DOS command | Device | PY32 (48 MHz) | CH32 edition and rate | RP2040 |
| --- | --- | --- | --- | --- | --- |
| 0 | `SND2LPT COVOX` | Covox Speech Thing | 96 kHz | All · 96 kHz | 96 kHz |
| 1 | `SND2LPT STEREO` | Stereo-On-1 | 96 kHz | All · 96 kHz | 96 kHz |
| 2 | `SND2LPT FTL` | FTL Sound Adapter | 96 kHz | All · 96 kHz | 96 kHz |
| 3 | `SND2LPT DSS` | Disney Sound Source | 7 kHz | All · 7 kHz | 7 kHz |
| 4 | `SND2LPT OPL2` | AdLib / OPL2LPT | 32 kHz | OPL2 · 24 kHz | 32 kHz |
| 5 | `SND2LPT TND` | Tandy 3-Voice | 48 kHz | PSG · 48 kHz | 48 kHz |
| 6 | `SND2LPT CMS` | Game Blaster (CMS) | 48 kHz | PSG · 48 kHz | 48 kHz |
| 7 | `SND2LPT MIDI` | General MIDI | Sine · 24 kHz | MIDI · sine · 24 kHz | GM.DLS · 24 kHz |
| 8 | `SND2LPT SID` | Innovation SSI-2001 | 32 kHz | Unavailable | 32 kHz |
| 9 | `SND2LPT AY` | Covox Sound Master / dual AY8930 | 32 kHz | PSG · 32 kHz | 32 kHz |
| 10 | `SND2LPT OPL3` | OPL3LPT / Yamaha YMF262 | Unavailable | Unavailable | 32 kHz |
| 11 | `SND2LPT MT32` | Roland MT-32 | Unavailable | Unavailable | Roland · 32 kHz |
| 12 | `SND2LPT CM32L` | Roland CM-32L | Unavailable | Unavailable | Roland · 32 kHz |

PY32 and CH32 rates assume a 48 MHz clock. The multi-device RP2040 firmware runs at 153.6 MHz. It repeats samples for I2S or stereo PWM output at 96 kHz. PY32 and the multi-device RP2040 image start in OPL2 mode and drive ACK, BUSY, and PE. CH32 starts in Tandy, OPL2, or MIDI mode according to the edition and drives ACK only. Select Stereo-On-1 and FTL manually on CH32.

The [Roland firmware](rp2040/roland/README.md#sound-and-compatibility) uses both RP2040 cores. Eight melodic parts and one rhythm part share **32 partials**.
A note can use one to four partials. Games can reassign MIDI channels, upload up to 64 custom timbres and select four reverb modes.

**OPL3 on RP2040.** Use `SND2LPT OPL3` for ports `388–38B`. It supports 18 two-operator channels or up to six four-operator pairs plus six two-operator channels. It supports eight waveforms, rhythm and stereo outputs A/B. This YMF262 approximation updates envelopes in blocks of 16 samples. It covers FM only. Sound Blaster digital audio and DMA are outside this mode.

> [!NOTE]
> The CH32V003F4P6 has 16 KiB of application flash and 2 KiB of SRAM. This memory limit requires three firmware editions. The files are `CH32PSG.BIN`, `CH32OPL2.BIN` and `CH32MIDI.BIN`. All three editions include the four DAC modes. None includes SID. You can change editions with WCH-LinkE or use the VOXF loader from DOS or Windows 95/98.

See the [DOS guide](dos/README.md) for port trapping, diagnostics, MIDI mapping and examples. See the [Windows 3.1/95/98 driver kit](win/README.md) for VxD, MMSYSTEM MIDI/Wave, and tray switcher setup.

## Install PY32 firmware

Use [SND2LPT.BIN](docs/firmware/SND2LPT.BIN) with the [PY32 web flasher](https://xrip.github.io/SND2LPT/docs/flasher.html) or Python 3 with pyserial. The flasher erases the application flash. First, save any existing firmware that you want to keep.

**Disconnect the DB25 first.** The UART uses LPT data lines D2 and D3. The adapter RX input must tolerate 5 V. Its TX output must supply at least 3.5 V for a logic high.

1. Disconnect power. Leave the adapter power lead disconnected.
2. At [J4](pcb/README.md#programming-and-recovery), connect the adapter ground to pin 4. Connect RX to pin 1. Connect TX to pin 2.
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
3. Disconnect the DB25. Disconnect power. Find the square pad at [J4](pcb/README.md#programming-and-recovery) pin 1.
4. Connect WCH-LinkE **GND to J4 pin 4**. Connect **SWIO to J4 pin 5**. Leave pins 1, 2, 3 and 6 open.
5. Supply 5 V through J2. Run `minichlink -i`. Stop if the programmer does not detect a CH32V003.
6. To enable later LPT updates, install the optional VOXF loader below. Skip this step if you always use WCH-LinkE.
7. Run **one** command from the table. It replaces the application at `0x08000000` and restarts the MCU.

| Sound modes in addition to the four DAC modes | WCH-LinkE command |
| --- | --- |
| Tandy, Game Blaster and dual AY | `minichlink -w CH32PSG.BIN flash -b` |
| AdLib OPL2 | `minichlink -w CH32OPL2.BIN flash -b` |
| General MIDI | `minichlink -w CH32MIDI.BIN flash -b` |

After programming, complete these checks.

1. Check for `Image written.` and no errors.
2. Disconnect power. Disconnect WCH-LinkE.
3. Connect the DB25. Supply 5 V through J2.
4. Test playback in a [supported mode](#sound-modes).

For CH32 pin numbers, use the [pin map](docs/pinout.svg) and the [WCH package drawing](https://akizukidenshi.com/goodsaffix/CH32V003.pdf#page=12). VSS is pin 7, STROBE is pin 8, VDD is pin 9 and ACK is PA1. Data bits D0 through D7 use pins 10 through 17. For wiring checks, run `SND2LPT PINS` in the [DOS guide](dos/README.md#check-the-connection).

<details>
<summary>Optional VOXF loader for CH32 updates over LPT</summary>

Install this loader for updates from DOS or Windows 95/98. **This procedure replaces the factory loader** in the [1,920-byte boot region](https://github.com/cnlohr/ch32fun/blob/master/minichlink/chips.c#L2-L19) at `0x1FFFF000`.

Keep the DB25 disconnected. Leave WCH-LinkE connected. Use the same terminal and directory as for the application. Stop if any command fails.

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

Choose the firmware for the game and the output for your [RP2040 board](pcb/rp2040/README.md).
The two Roland images contain the same synthesizer and sample bank. Only the audio output differs.

| Firmware | GY-PCM5102 I2S DAC | Stereo PWM | Modes | Startup |
| --- | --- | --- | --- | --- |
| **Roland MT-32 and CM-32L** | `RP32LA.uf2`<br>`rp2040-roland` | `RP32LAPW.uf2`<br>`rp2040-pwm-roland` | 11–12 | CM-32L |
| General MIDI · full 16-bit GM.DLS | `RP2040.uf2`<br>`rp2040` | `RP2040PW.uf2`<br>`rp2040-pwm` | 0–10 | OPL2 |

The table shows the UF2 filename above the CMake preset. Source builds put the file in `build/<preset>/rp2040/`.

### Roland firmware kit

Use an RP2040 with **at least 2 MiB of flash**. The kit needs Python 3.9 or later on the setup computer.
You can make both images without a compiler or the Pico SDK.

1. Extract [SND2LPT-Roland.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Roland.zip).
2. Put [your three ROM files](rp2040/roland/README.md#rom-files) next to `make_uf2.py`. The kit contains no ROMs.
3. Run `python make_uf2.py` in that directory.
4. Choose `RP32LA.uf2` for I2S or `RP32LAPW.uf2` for PWM in the clock directory below.

| Directory | Core clock | Core voltage request | PWM carrier |
| --- | ---: | ---: | ---: |
| `200MHZ` (default) | 200 MHz | 1.15 V | 160 kHz |
| `400MHZ` (overclock) | 400 MHz | 1.30 V | 128 kHz |

The overclock can fail to start on some boards. Keep the ROMs and generated images local.
See the [source build](rp2040/roland/README.md#build) for other clock options and the [timing tests](#performance) for measured and estimated performance.

### Multi-device firmware

The default RP2040 firmware uses the **full 16-bit GM.DLS bank**. Use at least **4 MiB of flash**.
[Build a full UF2](#build-and-test) with your local `gm.dls`. Keep that UF2 for future bank changes.
The [RP2040 kit](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-RP2040.zip) supplies application updates. A BIN file contains no sample bank.

This firmware supports modes 0–10, including OPL3. General MIDI uses 24 voices at 24 kHz.
[MT-32 mapping](dos/README.md#mt-32-program-mapping) selects similar GM instruments and accepts channel assignments.
For custom timbres, use the separate Roland firmware. Only PY32 and CH32 use the sine MIDI engine.

### Install the UF2 over USB

Use USB BOOTSEL for a blank board or to recover a board that cannot start the LPT updater.
If SND2LPT already runs, you can also [install a full UF2 over LPT](#update-firmware-from-dos).

The YD-RP2040 module supports USB installation without an external programmer.

1. Hold the `BOOT` button on the YD-RP2040 module.
2. Connect the USB-C port of the module to your PC.
3. Release `BOOT` when the USB drive appears.
4. Copy the UF2 for your firmware and output to the drive.
5. After the board restarts, connect the DB25 to a compatible LPT port.
6. Connect the GY-PCM5102 jack (I2S) or `J2` (PWM) to powered speakers or a line input.

The DB25 connects directly to `GP1`–`GP17` without a level shifter. Install only one audio output on the board.

| Pin | I2S | Stereo PWM |
| --- | --- | --- |
| `GP26` | Data | Left |
| `GP27` | BCLK | Right |
| `GP28` | LRCLK | Unused |

After installation, run [`SND2LPT DIAG`](dos/README.md#check-the-connection) in DOS to check the LPT connection.
In Windows, use [Status / Test pins](win/README.md#check-the-db25-pins) to check all 12 inputs and five return lines.
For Roland, select [MT-32 or CM-32L](#roland-mt-32-and-cm-32l-over-lpt) before you start the game.
The drivers disable General MIDI (7) on the Roland firmware. Use modes 11 and 12.

## Update firmware from DOS

Use the current `SND2LPT.COM` and a matching firmware file. A blank MCU needs [UART](#install-py32-firmware), [SWIO](#install-ch32-firmware) or [USB BOOTSEL](#install-rp2040-firmware) first.
The [Windows 95/98 tray program](win/README.md#update-firmware) accepts the same files.

**To switch between Roland and GM.DLS, use a full UF2.** For example, run `SND2LPT FLASH RP32LA.UF2` for Roland I2S.
Use `SND2LPT FLASH RP2040.UF2` to return to GM.DLS. Both banks start at flash offset `0x10000` and share the same space.
You can switch between MT-32 and CM-32L without flashing. Use `SND2LPT MT32` or `SND2LPT CM32L`.

<details>
<summary>DOS update steps, commands and recovery</summary>

- **PY32** requires an application with the LPT updater.
- **CH32** requires the VOXF loader and an application that can start it. Install VOXF via SWIO in [Install CH32 firmware](#install-ch32-firmware) first.
- **RP2040** accepts a full SND2LPT UF2 or a program-only BIN of up to 64 KiB. The BIN keeps the installed bank.

1. Stop playback. Disconnect the programmer. Leave BOOT open.
2. Connect the DB25. Supply 5 V through J2 (PY32/CH32) or USB-C (RP2040).
3. Copy `SND2LPT.COM` and one image to the same DOS directory.
4. Run the command for your application. Keep power and the cable connected until the command finishes.

| Application | Command for LPT1 |
| --- | --- |
| PY32 · all modes | `SND2LPT FLASH SND2LPT.BIN` |
| CH32 · PSG | `SND2LPT FLASH CH32PSG.BIN` |
| CH32 · OPL2 | `SND2LPT FLASH CH32OPL2.BIN` |
| CH32 · MIDI | `SND2LPT FLASH CH32MIDI.BIN` |
| RP2040 · GM.DLS I2S, 4 MiB | `SND2LPT FLASH RP2040.UF2` |
| RP2040 · GM.DLS PWM, 4 MiB | `SND2LPT FLASH RP2040PW.UF2` |
| RP2040 · Roland I2S, 2 MiB | `SND2LPT FLASH RP32LA.UF2` |
| RP2040 · Roland PWM, 2 MiB | `SND2LPT FLASH RP32LAPW.UF2` |

Use a UF2 from the current build. With an older SND2LPT loader, the program updates first.
Let the utility reconnect after the restart and install the bank. Wait for the final confirmation.
For a program update with the same bank, select the corresponding `.BIN` file. Do not rename the UF2.

For another port, put the port before `FLASH`. For example, use `SND2LPT LPT2 FLASH CH32MIDI.BIN`.

The utility unloads the resident driver. After the restart, run `SND2LPT LIST` and select a supported mode again.
If a bank transfer stops, wait at least five seconds and repeat the **full UF2** update. A partial bank can leave MIDI silent.

**If the update fails**, keep power connected. Check the [error message](dos/README.md#firmware-updates). Retry while the loader responds. If the loader does not respond, disconnect the DB25. Then use UART (PY32), WCH-LinkE (CH32), or USB BOOTSEL (RP2040).

On CH32, the active application starts VOXF, and VOXF checks PA2 at startup. A link from J4 pin 6 to pin 4 keeps VOXF active **only if VOXF starts**. This link cannot start VOXF. Leave pin 6 open for normal use.

The DOS utility and Windows tray have passed simulated loader checks. Physical LPT updates still need verification on the target PC.

</details>

## Build and test

Use CMake 3.21 or later, Ninja and Arm or RISC-V GCC. RP2040 also needs the Pico SDK. Build the DOS utility with NASM, Open Watcom 2.0 and Python 3. Build the Windows driver kit with Open Watcom 2.0. Run the [host tests](tests/README.md).

<details>
<summary>Build commands and image sizes</summary>

For PY32 and RP2040, install the Arm GNU tools. For RP2040, set `PICO_SDK_PATH` to the Pico SDK directory. For CH32, install xPack RISC-V GCC. Run the commands from the repository root.

```sh
cmake --preset release
cmake --build --preset release
```

For CH32 or RP2040, replace `release` in both commands with the preset in the table. Each target has a separate build directory.

| Preset | Output | Image bytes | Static SRAM bytes | Stack space |
| --- | --- | ---: | ---: | ---: |
| `release` | `build/release/SND2LPT.bin` | 45,620 | 7,228 | 964 |
| `rp2040` | `build/rp2040/rp2040/RP2040.uf2`, `RP2040.bin` | 57,368 + bank | 144,596 | 2 KiB |
| `rp2040-pwm` | `build/rp2040-pwm/rp2040/RP2040PW.uf2`, `RP2040PW.bin` | 57,368 + bank | 144,596 | 2 KiB |
| `rp2040-roland` | `build/rp2040-roland/rp2040/RP32LA.uf2`, `RP32LA.bin` | 46,648 + bank | 245,064 | 2 × 4 KiB |
| `rp2040-pwm-roland` | `build/rp2040-pwm-roland/rp2040/RP32LAPW.uf2`, `RP32LAPW.bin` | 46,472 + bank | 250,184 | 2 × 4 KiB |
| `ch32-psg` | `build/ch32-psg/CH32PSG.bin` | 12,996 | 1,308 | 740 |
| `ch32-opl2` | `build/ch32-opl2/CH32OPL2.bin` | 12,164 | 1,640 | 408 |
| `ch32-midi` | `build/ch32-midi/CH32MIDI.bin` | 15,296 | 1,460 | 588 |
| `ch32-boot` | `build/ch32-boot/CH32BOOT.bin` | 1,032 | 0 | Separate boot stack |

PY32 and CH32 sizes use Arm GCC 15.2.1 and RISC-V GCC 15.2.0. All RP2040 builds copy the application to RAM (`copy_to_ram`) for LPT updates. The GM and Roland banks stay in flash. The CH32 loader uses a separate 1,920-byte boot region. The application images use the main flash.

The standard RP2040 presets include GM.DLS. CMake fetches [embedded-midi-synth](https://github.com/xrip/embedded-midi-synth/tree/ce62eab9547577fa3d795e14231cee9468fff0a6) and builds its packer with a native GCC or Clang compiler. Windows defaults to `%SystemRoot%\System32\drivers\gm.dls`. The packed Windows bank takes 3,207,408 bytes. Keep the bank and the UF2 that contains it local.

```sh
cmake --preset rp2040
cmake --build --preset rp2040
```

For PWM, use `rp2040-pwm` in both commands. To use another DLS file, add `-DSND2LPT_GM_DLS=/path/to/gm.dls` to the first command. For an offline build, add `-DFETCHCONTENT_SOURCE_DIR_EMBEDDED_MIDI_SYNTH=/path/to/embedded-midi-synth`.

Build the DOS utility with Python 3, NASM and Open Watcom 2.0. The `WATCOM` variable specifies the compiler directory. On Windows it defaults to `E:\WATCOM`.
Copy `SND2LPT.COM` to the DOS PC. For a firmware update, also copy the selected image.

```sh
python dos/build.py
```

Use Open Watcom 2.0 and Python 3 on Windows. Build the driver kit before you check its binaries.

```powershell
pwsh -File win\build.ps1
python win\tests\check_binaries.py build\win
```

</details>

## Performance

### RP2040 · Roland MT-32 and CM-32L

**Estimated time left per 1 ms block.** The [dual-core simulation](tests/README.md#rp2040-timing-model) runs the compiled Roland firmware.
Each block contains 32 stereo frames at 32 kHz. Both cores share this deadline.
The figures include synthesis, mixing, reverb and estimated flash delays. MIDI input and output conversion use some of the remaining time.

| Model and workload | Free at 250 MHz · 1.15 V | Free at 400 MHz · 1.30 V |
| --- | ---: | ---: |
| MT-32 · factory mean | 629 µs · 62.9% | 768 µs · 76.8% |
| CM-32L · factory mean | 628 µs · 62.8% | 767 µs · 76.7% |
| MT-32 · slowest factory block | 403 µs · 40.3% | 627 µs · 62.7% |
| CM-32L · slowest factory block | 400 µs · 40.0% | 625 µs · 62.5% |
| MT-32 · 32 different PCM loops, slowest block | 298 µs · 29.8% | 421 µs · 42.1% |
| CM-32L · 32 different PCM loops, slowest block | 294 µs · 29.4% | 420 µs · 42.0% |

Each factory test starts with 30 or 32 partials. The test covers all 128 programs on both models.
The time for one block depends on the program and the flash access pattern.
Both [clock options](rp2040/roland/README.md#clock-selection) exceed the rated clock. The emulator cannot check stability on your board.

**Earlier hardware measurements at 200 MHz.** The [flash test](tests/README.md#physical-rp2040-benchmark) measured 8,192 blocks.
The mean was 510.9 µs. The maximum was 773 µs. Every block met the deadline.
The [GPIO test](tests/README.md#gpio-loopback) with simultaneous bank uploads reached 982 µs.
Those hardware results apply to an earlier revision. The table above uses the current I2S build with the PCM cache.

The Roland firmware uses 48 KiB of SRAM to cache PCM samples. Code and static data leave 17,080 bytes of main SRAM for I2S and 11,960 bytes for PWM.
Each core has a separate 4 KiB stack.

### RP2040 · Multi-device firmware

**Estimated free time on core 0.** These builds run at 153.6 MHz. Core 1 remains available.
The 250 and 400 MHz columns project the same workloads at higher clocks. They do not select build options.
The [test](tests/README.md#rp2040-timing-model) includes output conversion and estimates the flash delays for GM.DLS.
It excludes LPT interrupts and command processing.

| Mode and workload | Rate | Free at 153.6 MHz | Free at 250 MHz | Free at 400 MHz |
| --- | ---: | ---: | ---: | ---: |
| Covox and FTL | 96 kHz | 86.1% | 91.5% | 94.7% |
| Stereo-On-1 | 96 kHz | 86.4% | 91.6% | 94.8% |
| DSS · 7 kHz input | 96 kHz | 85.6% | 91.1% | 94.5% |
| Tandy · 4 voices | 48 kHz | 88.4% | 92.9% | 95.6% |
| CMS · 12 voices with envelopes | 48 kHz | 76.0% | 85.3% | 90.8% |
| Dual AY · 6 voices, compatibility mode | 32 kHz | 81.0% | 88.3% | 92.7% |
| Dual AY · 6 voices, expanded mode | 32 kHz | 72.8% | 83.3% | 89.6% |
| SID · 3 voices with filter | 32 kHz | 82.3% | 89.1% | 93.2% |
| OPL2 · 9 FM channels | 32 kHz | 81.5% | 88.6% | 92.9% |
| OPL3 · 18 × 2 operators | 32 kHz | 65.0% | 78.5% | 86.6% |
| OPL3 · 6 × 4 and 6 × 2 operators | 32 kHz | 58.8% | 74.7% | 84.2% |
| OPL3 · 6 × 4 operators and rhythm | 32 kHz | 53.3% | 71.3% | 82.1% |
| GM.DLS · 24 melodic voices | 24 kHz | 19.2% | 47.4% | 65.3% |
| GM.DLS · 20 melodic voices and 4 drums | 24 kHz | 19.4% | 47.6% | 65.4% |

The table shows 32 ms averages for PWM. I2S used 16 fewer cycles per frame in these tests.
The GM.DLS firmware leaves 117,548 bytes of main SRAM.

### PY32 and CH32

The next table shows **CPU load**. The measurements used one chip of each type at 48 MHz.
PY32 figures cover synthesis alone. CH32 figures include approximately 85 cycles per PWM interrupt.
See [LPT load measurements](docs/LPT_STRESS.md) for sustained and burst input tests.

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
- The OPL2 and OPL3 synthesizers use the log-sine table and waveform definitions from [Nuked-OPL3-fast](https://github.com/tgies/Nuked-OPL3-fast) (Tony Gies, derived from [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) by Nuke.YKT, LGPL-2.1+). The OPL3 register layout follows the [Yamaha YMF262 data sheet](https://oplx.com/opl3/docs/ymf262.pdf).
- The Tandy and CMS synthesizers derive from Aaron Giles' BSD-3-clause `square.cpp` ([DREAMM](https://aarongiles.com/dreamm/) / [PicoGUS](https://github.com/polpo/picogus) by Ian Scott), checked against [MAME](https://github.com/mamedev/mame) (`sn76496.cpp`, `saa1099.cpp`).
- The Dual AY8930 synthesizer uses timing and duty tables from [MAME](https://github.com/mamedev/mame) (`ay8910.cpp`). Its `R14`/`R15` stereo routing and 8-bit DAC behavior for the Covox Sound Master follow [86Box](https://github.com/86Box/86Box).
- The SID synthesizer derives its 256-entry waveform and cutoff tables for the MOS 6581 from [reSID](https://github.com/daglem/reSID) (Dag Lem, GPL-2+).
- General MIDI uses GM.DLS samples on RP2040 and sine synthesis on PY32 and CH32. Both engines use [embedded-midi-synth](https://github.com/xrip/embedded-midi-synth) and support MT-32 preset remapping for DreamBlaster S2P. It works with Peter De Wachter's [softmpu](https://github.com/pdewacht/softmpu) (fork of [bjt42/softmpu](https://github.com/bjt42/softmpu)) and [s2ptools](https://github.com/pdewacht/s2ptools).
- The [dedicated Roland engine](rp2040/roland/NOTICE.md) uses algorithms from Munt and PicoFaceCM.
- The DOS utility uses I/O virtualization patterns for EMM386 and QEMM from Peter De Wachter's [adlipt](https://github.com/pdewacht/adlipt), [tndlpt](https://github.com/pdewacht/tndlpt), and [cmslpt](https://github.com/pdewacht/cmslpt).
- The PY32 register definitions use layouts checked against `py32f003x8.h` from [IOsetting/py32f0-template](https://github.com/IOsetting/py32f0-template).
- The PCB, case and viewer use [KiCad](https://www.kicad.org/), [InteractiveHtmlBom](https://github.com/openscopeproject/InteractiveHtmlBom), [CadQuery](https://github.com/CadQuery/cadquery), and [Three.js](https://threejs.org/).
- The firmware, drivers and tests use [Unicorn Engine](https://www.unicorn-engine.org/), the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), [rp2040js](https://github.com/wokwi/rp2040js), and [Open Watcom 2.0](https://github.com/open-watcom/open-watcom-v2).
