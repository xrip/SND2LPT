# SND2LPT

SND2LPT is a stereo sound card for the DOS parallel port. Use [SND2LPT.COM](dos/SND2LPT.COM) to select a sound mode.

**Fit only one MCU.** PY32 supports all ten modes in one image. CH32 uses three separate firmware editions.

[Gerbers and drill files](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Gerbers.zip) · [KiCad project](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-KiCad.zip) · [DOS utility and firmware](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip) · [All downloads](https://github.com/xrip/SND2LPT/releases/tag/SND2LPT)

| PY32F003F18P6TU · U1 on the front | CH32V003F4P6 · U2 on the back |
| --- | --- |
| [![Front with U1](docs/renders/top.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=py32) | [![Back with U2](docs/renders/bottom.png)](https://xrip.github.io/SND2LPT/docs/viewer.html?chip=ch32) |
| [Install PY32 firmware via UART](#install-py32-firmware) | [Install CH32 firmware via SWIO](#install-ch32-firmware) |

[3D viewer and interactive BOM](https://xrip.github.io/SND2LPT/docs/viewer.html) · [Parts list](docs/bom.csv) · [PCB assembly](pcb/README.md) · [Schematic](docs/schematic.pdf) · [Pin map](docs/pinout.svg) · [Case](case/README.md)

## Start here

1. Assemble the [41.5 × 39 mm PCB](pcb/README.md).
2. Install the firmware. Use a [UART adapter for PY32](#install-py32-firmware) or [WCH-LinkE for CH32](#install-ch32-firmware).
3. Disconnect the programmer. Connect the DB25 to a compatible LPT port. Supply 5 V through J2.
4. Connect J3 to powered speakers or a line input. Start at low volume.
5. Copy [SND2LPT.COM](dos/SND2LPT.COM) to the DOS PC. Run `SND2LPT LIST`.
6. Select a [sound mode](#sound-modes) that your firmware supports. For example, run `SND2LPT COVOX` for LPT1.

If you used the previous DOS driver, unload it with the old utility or restart DOS first. The new utility uses a different resident driver ID.

The board connects directly to the host. Check the host output levels and the voltage tolerance of its status inputs. At a 5 V supply, the PY32 requires at least 3.5 V for a logic high. Use level conversion if necessary. The prototype still needs physical checks for LPT timing, audio noise and enclosure fit.

## Sound modes

An unsupported request leaves CH32 in its previous mode. The DOS utility sends mode requests without waiting for confirmation.

| ID | DOS command | Device | PY32 | CH32 edition and rate |
| --- | --- | --- | --- | --- |
| 0 | `SND2LPT COVOX` | Covox Speech Thing | 96 kHz | All · 96 kHz |
| 1 | `SND2LPT STEREO` | Stereo-On-1 | 96 kHz | All · 96 kHz |
| 2 | `SND2LPT FTL` | FTL Sound Adapter | 96 kHz | All · 96 kHz |
| 3 | `SND2LPT DSS` | Disney Sound Source | 7 kHz | All · 7 kHz |
| 4 | `SND2LPT OPL2` | AdLib / OPL2LPT | 32 kHz | OPL2 · 24 kHz |
| 5 | `SND2LPT TND` | Tandy 3-Voice | 48 kHz | PSG · 48 kHz |
| 6 | `SND2LPT CMS` | Game Blaster | 48 kHz | PSG · 48 kHz |
| 7 | `SND2LPT MIDI` | DreamBlaster S2P | 24 kHz | MIDI · 24 kHz |
| 8 | `SND2LPT SID` | Innovation SSI-2001 | 32 kHz | Unavailable |
| 9 | `SND2LPT AY` | Covox Sound Master / dual AY8930 | 32 kHz | PSG · 32 kHz |

The rates assume a 48 MHz clock. PY32 starts in OPL2 mode. CH32 starts in Tandy, OPL2 or MIDI mode according to the edition. Select Stereo-On-1 and FTL manually on CH32. Only PY32 drives BUSY and PE through R3 and R4.

See the [DOS guide](dos/README.md) for port trapping, diagnostics, MIDI mapping and examples.

## Install PY32 firmware

Use [SND2LPT.BIN](docs/firmware/SND2LPT.BIN) with the [PY32 web flasher](https://xrip.github.io/SND2LPT/docs/flasher.html) or Python 3 with pyserial. The flasher erases the application flash. Save any firmware you need to keep first.

**Disconnect the DB25 first.** The UART uses LPT data lines D2 and D3. The adapter RX input must tolerate 5 V. Its TX output must supply at least 3.5 V for a logic high.

1. Disconnect power. Leave the adapter power lead open.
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
6. To enable later DOS updates, [install the VOXF loader once](ch32/README.md#optional-voxf-loader). Skip this step if you always use WCH-LinkE.
7. Run **one** command from the table. It replaces the application and restarts the MCU.

| Sound modes in addition to the four DAC modes | WCH-LinkE command |
| --- | --- |
| Tandy, Game Blaster and dual AY | `minichlink -w CH32PSG.BIN flash -b` |
| AdLib OPL2 | `minichlink -w CH32OPL2.BIN flash -b` |
| General MIDI | `minichlink -w CH32MIDI.BIN flash -b` |

Check for `Image written.` and no errors. Disconnect power and WCH-LinkE. Connect the DB25 and restore power through J2. Test playback in a [supported mode](#sound-modes).

## Update firmware from DOS

Use this option for an update or a retry **when you have no programmer**. A blank MCU needs [UART](#install-py32-firmware) or [SWIO](#install-ch32-firmware) first.

- **PY32** requires an application with the LPT updater.
- **CH32** requires the VOXF loader and an application that can start it. Use SWIO to install `CH32BOOT.BIN`.

1. Stop playback. Disconnect the programmer. Leave BOOT open.
2. Connect the DB25 and supply power through J2.
3. Copy `SND2LPT.COM` and one application from [SND2LPT-DOS.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip) to the same DOS directory.
4. Run the command for your application. Keep power and the cable connected until the command finishes.

| Application | Command for LPT1 |
| --- | --- |
| PY32 · all modes | `SND2LPT FLASH SND2LPT.BIN` |
| CH32 · PSG | `SND2LPT FLASH CH32PSG.BIN` |
| CH32 · OPL2 | `SND2LPT FLASH CH32OPL2.BIN` |
| CH32 · MIDI | `SND2LPT FLASH CH32MIDI.BIN` |

For another port, put the port before `FLASH`. For example, use `SND2LPT LPT2 FLASH CH32MIDI.BIN`.

The utility unloads the resident driver. After the restart, select the sound mode again and check playback.

**If the update fails**, keep power connected. Check the [error message](dos/README.md#firmware-updates). Retry while the loader responds. If the loader does not respond, disconnect the DB25 and use the programmer for your MCU.

The DOS utility sent all four applications to a simulated loader. Updates through a physical DOS parallel port still need a test.

## Build and test

Use CMake 3.21 or later and Ninja. Install Arm GNU tools for PY32 or xPack RISC-V GCC for CH32. Run the commands from the repository root.

```sh
cmake --preset release
cmake --build --preset release
```

For CH32, replace `release` in both commands with the preset in the table. Each target has a separate build directory.

| Preset | Output | Image bytes | Static SRAM bytes | SRAM left for stack |
| --- | --- | ---: | ---: | ---: |
| `release` | `build/release/SND2LPT.bin` | 45,508 | 7,228 | 964 |
| `ch32-psg` | `build/ch32-psg/CH32PSG.bin` | 12,416 | 1,308 | 740 |
| `ch32-opl2` | `build/ch32-opl2/CH32OPL2.bin` | 11,496 | 1,640 | 408 |
| `ch32-midi` | `build/ch32-midi/CH32MIDI.bin` | 14,708 | 1,460 | 588 |
| `ch32-boot` | `build/ch32-boot/CH32BOOT.bin` | 1,032 | 0 | Separate boot stack |

These sizes use Arm GCC 15.2.1 and RISC-V GCC 15.2.0. The CH32 loader uses a separate 1,920-byte boot region. The application images use the main flash.

Build the DOS utility with NASM.

```sh
nasm -f bin -I dos/ -Wall -Wno-reloc-abs-word -Werror -o dos/SND2LPT.COM dos/snd2lpt.asm
```

Run the [host tests](tests/README.md). See [PY32 measurements](docs/LPT_STRESS.md) and [CH32 measurements](ch32/README.md#measurements) for the limits of the test workloads.

## View the assembly

Open [the PCB viewer](https://xrip.github.io/SND2LPT/docs/viewer.html). For offline use, open `docs/viewer.html` from a local copy of the repository. Select the MCU in the header.

Select **PCB only** to see the populated side. Select a part in the BOM to highlight it. Click a component in 3D to find its row. Press Escape to clear the selection.

## License and Credits

- Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru).
- Licensed under the **GNU General Public License v3.0** ([LICENSE](LICENSE)).
- Inspired by [picovox](https://github.com/picovox/picovox) (LPT protocol, multi-device architecture, and `PCVX.COM` mode-switch specification) and the [Serdaco](https://www.serdashop.com/) parallel-port audio ecosystem (`OPL2LPT`, `TNDLPT`, `CMSLPT`, `DreamBlaster S2P`).
- `py32/wf_rom.h` uses the log-sine lookup table from [Nuked-OPL3-fast](https://github.com/tgies/Nuked-OPL3-fast) (Tony Gies, derived from [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) by Nuke.YKT, LGPL-2.1+).
- `py32/square_synth.c` is an integer port derived from Aaron Giles' BSD-3-clause `square.cpp` ([DREAMM](https://aarongiles.com/dreamm/) / [PicoGUS](https://github.com/polpo/picogus) by Ian Scott), checked against [MAME](https://github.com/mamedev/mame) (`sn76496.cpp`, `saa1099.cpp`).
- `py32/ay_synth.c` implements a Dual AY8930 synthesizer using [MAME](https://github.com/mamedev/mame) (`ay8910.cpp`) timing and duty tables, and [86Box](https://github.com/86Box/86Box) Covox Sound Master `R14`/`R15` stereo routing and 8-bit DAC behavior.
- `py32/sid_tables.h` derives its 256-entry MOS 6581 combined waveform and cutoff tables from [reSID](https://github.com/daglem/reSID) (Dag Lem, GPL-2+).
- `py32/midi_synth.c` implements a 6-waveform General MIDI wavetable and drum synth with MT-32 preset remapping for DreamBlaster S2P. It works with Peter De Wachter's [softmpu](https://github.com/pdewacht/softmpu) (fork of [bjt42/softmpu](https://github.com/bjt42/softmpu)) and [s2ptools](https://github.com/pdewacht/s2ptools).
- `dos/snd2lpt.asm` draws on EMM386/QEMM I/O virtualization patterns from Peter De Wachter's [adlipt](https://github.com/pdewacht/adlipt), [tndlpt](https://github.com/pdewacht/tndlpt), and [cmslpt](https://github.com/pdewacht/cmslpt).
- `py32/py32f003_regs.h` uses register layouts checked against `py32f003x8.h` from [IOsetting/py32f0-template](https://github.com/IOsetting/py32f0-template).
- PCB, enclosure, viewer, and test tooling use [KiCad](https://www.kicad.org/), [InteractiveHtmlBom](https://github.com/openscopeproject/InteractiveHtmlBom), [CadQuery](https://github.com/CadQuery/cadquery), [Three.js](https://threejs.org/), and [Unicorn Engine](https://www.unicorn-engine.org/).
