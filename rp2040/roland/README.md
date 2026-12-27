# Roland MT-32 and CM-32L for SND2LPT

This dedicated RP2040 image starts as a CM-32L. Switch to the MT-32 with
`SND2LPT MT32` and back with `SND2LPT CM32L`. Both commands use the existing
S2P transport and MPU-401 ports `330–331`. The general-purpose images
still provide the other sound devices.

## Build

Use a board with at least **2 MiB of flash**, the project’s [RP2040 build tools](../../README.md#build-and-test)
and Python 3.9 or later. Put these local files in `build/roland-roms/` at the repository root.
The converter checks size and SHA-1 against [Munt's ROM catalog](https://github.com/munt/munt/blob/master/mt32emu/src/ROMInfo.cpp).

| Local filename | Revision | Bytes | SHA-1 |
| --- | --- | ---: | --- |
| `MT32_CONTROL.ROM` | MT-32 1.07, merged | 65,536 | `b083518fffb7f66b03c23b7eb4f868e62dc5a987` |
| `CM32L_CONTROL.ROM` | CM-32L 1.02 | 65,536 | `a439fbb390da38cada95a7cbb1d6ca199cd66ef8` |
| `CM32L_PCM.ROM` | CM-32L | 1,048,576 | `289cc298ad532b702461bfc738009d9ebe8025ea` |

The first 512 KiB of CM-32L PCM contain the entire MT-32 PCM bank.
`pack.py` checks this region too. It rearranges the logarithmic sample bits,
expands compressed timbres and extracts parameter limits and factory settings.
The RP2040 runs its own controller. The control ROM executable code stays off the board.

From the repository root, with `PICO_SDK_PATH` set, build the version for your output.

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
Keep ROMs, packed banks and images containing sample data local.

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

Use a separate build directory to preserve the default configuration.
For 400 MHz, replace `250` with `400` in both the directory name and the setting.

```sh
cmake --preset rp2040-roland -B build/rp2040-roland-250 -DSND2LPT_ROLAND_MHZ=250
cmake --build build/rp2040-roland-250
```

## Install and play

1. Select the image for the [populated audio circuit](../../pcb/rp2040/README.md).
2. Hold BOOT while you connect USB. Copy the **UF2** to the BOOTSEL drive.
   Repeat this step when changing between GM.DLS and Roland or replacing the bank.
3. Use the current [DOS utility](../../dos/README.md) or the [Windows driver kit](../../win/README.md).
   Select `MT32` (11) or `CM32L` (12). Mode 7 resets the current Roland model.
   Under DOS, use `NOTSR` for software that drives S2P directly.
4. Select Roland MT-32 or CM-32L output in the application.
   The DOS driver and Windows VxD handle [MPU-401 playback](../../dos/README.md#mpu-401-playback) in UART and intelligent modes.

Use `SND2LPT FLASH RP32LA.BIN` or `SND2LPT FLASH RP32LAPW.BIN` for later application
updates. The DOS updater owns the first 64 KiB. The converted bank starts at
`0x10010000` and uses 1,151,948 bytes including the format tag. If the tag is
missing, MIDI playback stays silent and the updater remains available.

## Sound and compatibility

- DMA receives LPT words into a 32 KiB ring inside the DOS updater’s 64 KiB buffer.
  The firmware stops capture before the updater writes to that buffer.
- The engine runs at 32 kHz stereo with 32 LA32 partials. A note can use one to
  four partials. The two cores generate independent voices and mix separate
  halves of a block in slot order. Thumb-1 kernels handle PCM interpolation,
  waveform generation, ring modulation, stereo saturation and reverb filters.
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

The [physical benchmarks](../../tests/README.md#physical-rp2040-benchmark) ran
at 200 MHz with reverb and 30–32 partials at note onset. With the complete
[bank in flash](../../tests/roland/rp2040-xip-200mhz.csv), 8,192 blocks averaged
510.9 µs and peaked at 773 µs. The [SRAM test](../../tests/roland/rp2040-200mhz.csv)
used a smaller selection of patches for longer runs. Its 3,072 blocks averaged
564.5 µs and peaked at 765 µs. Both tests met the 1 ms deadline.

For an even PCM index the Thumb kernel reads both interpolation samples in
one aligned word. This saves about a quarter of the flash reads.

The [GPIO test](../../tests/README.md#gpio-loopback) used 32 different PCM loops and bank uploads.
The peak fell from 1,008 to 979 µs in one CM-32L I2S sweep. A longer run with the new kernel peaked at 982 µs.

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
