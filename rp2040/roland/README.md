# Roland MT-32 and CM-32L for SND2LPT

The RP2040 synthesizes MT-32 and CM-32L audio on the board. One firmware image supports both models.
The DOS or Windows driver emulates the MPU-401 at ports `330h` and `331h`. It sends MIDI and SysEx over the parallel port.

The board starts in CM-32L mode. Run `SND2LPT MT32` or `SND2LPT CM32L` before the game starts.
Changing models resets the synthesizer and clears the game’s custom timbres. The sample bank stays in flash.

## Make a UF2 from the release kit

Use a board with at least **2 MiB of flash**. You need Python 3.9 or later on the setup computer.
The [Roland kit](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Roland.zip) contains the compiled applications and the converter. It contains no ROMs or sample bank.

1. Extract the ZIP. Keep the `200MHZ` and `400MHZ` directories.
2. Put the [three ROM files](#rom-files) next to `make_uf2.py`.
3. Run `python make_uf2.py` in that directory. The script writes four UF2 files.
4. Choose `200MHZ` for the default clock or `400MHZ` for the [overclock](#clock-selection).
5. [Install](#install-and-play) `RP32LA.uf2` for I2S or `RP32LAPW.uf2` for stereo PWM.

Both outputs use the same bank. Keep the ROMs, packed banks and generated UF2 files local.

## ROM files

The [Internet Archive listing](https://archive.org/details/mame-versioned-roland-mt-32-and-cm-32l-rom-files) uses the filenames in the first column.
Use the merged 64 KiB MT-32 control ROM. Rename the three files as shown.
The converter checks the size and SHA-1 against [Munt's ROM catalog](https://github.com/munt/munt/blob/master/mt32emu/src/ROMInfo.cpp).

| Archive filename | Local filename | Revision | SHA-1 |
| --- | --- | --- | --- |
| `mt32_ctrl_1_07.rom` | `MT32_CONTROL.ROM` | MT-32 1.07, merged | `b083518fffb7f66b03c23b7eb4f868e62dc5a987` |
| `cm32l_ctrl_1_02.rom` | `CM32L_CONTROL.ROM` | CM-32L 1.02 | `a439fbb390da38cada95a7cbb1d6ca199cd66ef8` |
| `cm32l_pcm.rom` | `CM32L_PCM.ROM` | CM-32L, 1 MiB | `289cc298ad532b702461bfc738009d9ebe8025ea` |

The first 512 KiB of CM-32L PCM contain the entire MT-32 PCM bank.
`pack.py` checks this region too. It rearranges the logarithmic sample bits,
expands compressed timbres and extracts parameter limits and factory settings.
The RP2040 runs its own controller. The control ROM executable code stays off the board.

## Build

For a source build, install the [RP2040 build tools](../../README.md#build-and-test) and Python 3.9 or later.
Put the [three ROM files](#rom-files) in `build/roland-roms/` at the repository root.
Set `PICO_SDK_PATH` to the Pico SDK directory. Run the commands from the repository root.

| Output | Configure preset | Files under `build/<preset>/rp2040/` |
| --- | --- | --- |
| GY-PCM5102 I2S | `rp2040-roland` | `RP32LA.uf2`, `RP32LA.bin` |
| Stereo PWM | `rp2040-pwm-roland` | `RP32LAPW.uf2`, `RP32LAPW.bin` |

```sh
cmake --preset rp2040-roland
cmake --build --preset rp2040-roland
```

For PWM, use `rp2040-pwm-roland` in both commands. To keep the ROMs elsewhere,
add `-DSND2LPT_ROLAND_ROMS=/path/to/roms` to the configure command.

I2S uses GP26 for data, GP27 for BCLK and GP28 for LRCLK.
Stereo PWM uses GP26 for left and GP27 for right.

### Clock selection

The default is **200 MHz at 1.15 V** per the [RP2040 datasheet, section 2.15.3](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf#page=179).
For operation at the default regulator voltage, configure with
`-DSND2LPT_ROLAND_MHZ=128`. On the test board at 128 MHz, 192 of 8,192
factory-program blocks exceeded 1 ms. Use 200 MHz for full polyphony.

The optional 250, 256 and 400 MHz builds are overclocks. They can fail to boot.
The emulator checks the requested regulator setting and audio timing. It cannot
check voltage, temperature or stability on a physical board.

| `SND2LPT_ROLAND_MHZ` | Core voltage request | Flash clock | PWM carrier |
| ---: | ---: | ---: | ---: |
| 128 | Reset default | 64 MHz | 128 kHz |
| 200 (default) | 1.15 V | 50 MHz | 160 kHz |
| 250 | 1.15 V | 62.5 MHz | 160 kHz |
| 256 | 1.15 V | 64 MHz | 128 kHz |
| 400 | 1.30 V | 66.7 MHz | 128 kHz |

Use a separate directory for each overclock. Choose one pair of commands for **400 MHz at 1.30 V**.

**I2S** produces `build/rp2040-roland-400/rp2040/RP32LA.uf2`.

```sh
cmake --preset rp2040-roland -B build/rp2040-roland-400 -DSND2LPT_ROLAND_MHZ=400
cmake --build build/rp2040-roland-400
```

**Stereo PWM** produces `build/rp2040-pwm-roland-400/rp2040/RP32LAPW.uf2`.

```sh
cmake --preset rp2040-pwm-roland -B build/rp2040-pwm-roland-400 -DSND2LPT_ROLAND_MHZ=400
cmake --build build/rp2040-pwm-roland-400
```

For 250 MHz, replace `400` with `250` in the directory names and the clock setting.

## Install and play

Select the full UF2 for the [audio circuit on your board](../../pcb/rp2040/README.md). Use `RP32LA.UF2` for I2S or `RP32LAPW.UF2` for PWM.
Choose the 200 MHz or 400 MHz directory before you copy the file.

- **Blank board or recovery.** Hold BOOT while connecting USB. Release BOOT when the drive appears. Copy the full UF2. After restart, connect the [LPT cable and audio output](../../README.md#install-rp2040-firmware).
- **DOS.** If the board already runs SND2LPT, run `SND2LPT FLASH RP32LA.UF2` for I2S or `SND2LPT FLASH RP32LAPW.UF2` for PWM.
- **Windows 95/98.** Select [Update firmware...](../../win/README.md#update-firmware) in the tray and choose the same UF2.

For an LPT install, use a new SND2LPT UF2 with the bank updater. An older loader starts the new application first.
Wait for the second transfer to finish. Select the same model in the driver and the game. The default MPU-401 port is `330h`.

| Where you play | MT-32 (11) | CM-32L (12) |
| --- | --- | --- |
| [DOS](../../dos/README.md#resident-driver) | `SND2LPT MT32` | `SND2LPT CM32L` |
| [Windows 3.1 or 3.11](../../win/README.md#install-on-windows-31--311) | MT-32 in `SND2WIN.EXE` | CM-32L in `SND2WIN.EXE` |
| [Windows 95 or 98](../../win/README.md#install-on-windows-95--98) | MT-32 in `SND2TRAY.EXE` | CM-32L in `SND2TRAY.EXE` |

Both drivers handle [UART and intelligent playback](../../dos/README.md#mpu-401-playback).
Use the Windows driver for DOS games under Windows. In real DOS, add `NOTSR` only for software that writes directly to S2P.
The drivers disable mode 7 on this firmware. A direct PCVX request for mode 7 resets the current model.
Use the [multi-device firmware](../../README.md#install-rp2040-firmware) for General MIDI.

### Application and sample bank

The application occupies the first 64 KiB of flash. The shared bank starts at `0x10010000`.
It contains 1,048,576 bytes of PCM, 103,368 bytes of model data and the four-byte `LA32` tag.
Use the full UF2 when switching from GM.DLS or an older firmware without a bank.
For a program update with the same Roland bank, use `SND2LPT FLASH RP32LA.BIN` or `SND2LPT FLASH RP32LAPW.BIN`.

If a transfer stops, the previous bank may be incomplete. Wait at least five seconds, then repeat the **full UF2** update.
With no valid tag, the updater remains available and the driver disables modes 11 and 12.

### Check the connection and the DOS driver

Stop playback. Run [`SND2LPT DIAG`](../../dos/README.md#check-the-connection) to test the LPT data and control lines.
Then select a model and [start a game](../../README.md#roland-mt-32-and-cm-32l-over-lpt) to check the audio.

For a separate MPU-401 test, use `MPUTEST.COM` from [SND2LPT-DOS.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-DOS.zip).
To assemble [the same test](../../tests/rp2040/mpu401.asm) from source, run NASM from the repository root.

```sh
nasm -f bin tests/rp2040/mpu401.asm -o build/MPUTEST.COM
```

Copy `MPUTEST.COM` and `SND2LPT.COM` to the DOS PC. Start a [supported memory manager](../../dos/README.md#resident-driver). Run these commands.

```bat
SND2LPT MT32
MPUTEST
```

The test uses port `330h` and checks MPU commands, timed playback, IRQ 9 and UART mode.
A pass confirms the driver responses. It cannot verify the audio output.
The test leaves the controller in UART mode. Select the model again before you start a game.

## Sound and compatibility

- DMA receives LPT words into a 32 KiB ring inside the LPT updater's 64 KiB buffer.
  The firmware stops capture before the updater writes to that buffer.
- The engine renders 32 LA32 partials at 32 kHz in stereo. Each note uses one to four partials.
  Both cores share a queue of rendering jobs. They process the most expensive synth and ring modulation jobs first.
  The cores also share mixing and reverb work. Thumb-1 kernels handle PCM interpolation, waveform generation, ring modulation, stereo saturation and reverb filters.
- A 48 KiB SRAM cache holds up to twelve 4 KiB PCM waves. DMA fills the cache from flash between audio blocks.
  The LPT updater stops this DMA channel before it writes to flash.
- Eight melodic parts receive on MIDI channels 2–9 and rhythm on channel 10.
  System DT1 at `10 00 0D` sets the nine receive channels. Values 0–15 select
  MIDI channels 1–16. Value 16 disables a part. Several parts can share a channel.
  For example, `F0 41 10 16 12 10 00 0D 00 63 F7` moves part 1 to channel 1.
- The controller handles program changes, pitch bend, bend range, modulation, volume, pan, expression and sustain.
  It manages partial reserves, note stealing, patch edits and timbre edits.
  It supports rhythm setup, master tuning, reset and four reverb modes.
- A bank M transfer can contain all 64 user timbres. Edits take effect
  only after the Roland checksum passes. Reset and power cycling clear them.
- The audio reference is the 16-bit digital renderer in [PicoFaceCM](NOTICE.md),
  with per-partial pitch timing, 32-frame blocks and model-specific reverb gain.
  The output stage removes DC. I2S sends 16 bits per channel. PWM repeats each
  frame five times at 160 kHz or four times at 128 kHz. At 250 MHz the PWM
  divider is 1.25, so the counter still runs at 200 MHz on average.
- This is a sound engine for the one-way MIDI link. It does not implement panel
  controls, an LCD, SysEx readback, or the analog output filter of a physical unit.

## Timing

The [physical benchmarks](../../tests/README.md#physical-rp2040-benchmark) used an earlier firmware build
at 200 MHz with reverb and 30–32 partials at note onset. With the complete
[bank in flash](../../tests/roland/rp2040-xip-200mhz.csv), 8,192 blocks averaged
510.9 µs and peaked at 773 µs. The [SRAM test](../../tests/roland/rp2040-200mhz.csv)
used a smaller selection of patches for longer runs. Its 3,072 blocks averaged
564.5 µs and peaked at 765 µs. Both tests met the 1 ms deadline.

For an even PCM index the Thumb kernel reads both interpolation samples in
one aligned word. This saves about a quarter of the flash reads.

The [GPIO test](../../tests/README.md#gpio-loopback) used 32 different PCM loops and bank uploads.
The peak fell from 1,008 to 979 µs in one CM-32L I2S sweep. A longer hardware run on that revision peaked at 982 µs.

The [clock comparison](../../README.md#performance) estimates flash delays for sample reads.
The individual kernel tests below omit flash stalls and bus contention.

The table gives **modeled cycles per frame** in rp2040js 1.4.4. Each row
compares the same input in Arm GCC 15.2.1 at `-O3` and the Thumb-1 kernel.

| Operation | C | Thumb-1 |
| --- | ---: | ---: |
| PCM with interpolation | 113.9 | 63.6 |
| PCM ring slave | 76.7 | 34.1 |
| Square, fixed low cutoff | 166.5 | 44.5 |
| Sawtooth, changing cutoff | 209.3 | 138.1 |
| Ring modulation with direct signal | 17.5 | 16.0 |
| Stereo mix and saturation | 35.8 | 25.7 |
| All-pass filter | 17.4 | 16.3 |
| Comb filter | 60.4 | 40.2 |

See the [test instructions](../../tests/README.md#roland-mt-32-and-cm-32l)
for reproduction steps and [NOTICE.md](NOTICE.md) for source credits.
