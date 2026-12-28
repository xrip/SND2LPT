# SND2LPT checks

English · [Русский](README.ru.md)

Build the [firmware and DOS utility](../README.md#build-and-test) first. Run these commands from the repository root on Linux or WSL. The Python tests use Unicorn 2.1.4 and Arm GNU tools.

```sh
cc -O2 -std=c11 tests/ay_synth_test.c -o build/aytest
./build/aytest
cc -O2 -std=c11 -DSND2LPT_OPL3 -Ipy32 -Irp2040 tests/opl3_test.c py32/opl2_fast.c -o build/opl3test
./build/opl3test
cc -O2 -std=c11 -Ipy32 tests/midi_parser_test.c -o build/miditest
./build/miditest
cc -O2 -std=c11 tests/mpu401_test.c common/mpu401.c -o build/mputest
./build/mputest
python3 tests/arm_kernels.py
python3 tests/lpt_diag.py
python3 tests/lpt_flash.py
```

The C tests cover AY timers and envelopes, MIDI parsing and MT-32 program mapping. The MPU-401 test checks UART, direct messages, SysEx, timed playback, the conductor and clock rates of 1,000 and 1,024 Hz.
The Arm test compares one million frames per engine against C references for AY, CMS, MIDI and OPL2. The OPL3 test checks all six channel pairs, four algorithms, eight waveforms and rhythm routing.

The DIAG test runs the DOS utility and the PY32 firmware with a simulated cable. It checks 66 input swaps, 24 fixed input levels, missing replies, status wiring and manual entry. It does not measure electrical levels or real port timing.

The FLASH test runs `SND2LPT.COM` against simulated PY32, CH32 and RP2040 loaders.
It checks BIN updates, UF2 transfers, automatic loader upgrades, capacity errors, incorrect addresses and incomplete files.
It checks the data and both page checksums. It has no access to a physical LPT port.

To check the complete payload after an automatic loader upgrade, pass one or more local UF2 files.
The simulator compares every transmitted byte, including the first application upload.

```sh
python3 tests/lpt_flash.py build/rp2040/rp2040/RP2040.uf2 build/rp2040-roland/rp2040/RP32LA.uf2
```

The [rp2040js](https://github.com/wokwi/rp2040js) tests require Node.js and a Pico boot ROM. Both multi-device builds use the full GM.DLS bank.
The default path selects I2S. Pass the PWM build directory as the last argument for stereo PWM.

```sh
npm install --no-save rp2040js@1.4.4
node tests/rp2040/bus.mjs b2.bin
node tests/rp2040/dosbox.mjs b2.bin dosbox-x.exe jemm
node tests/rp2040/bus.mjs b2.bin build/rp2040-pwm/rp2040
node tests/rp2040/dosbox.mjs b2.bin dosbox-x.exe jemm build/rp2040-pwm/rp2040
```

The emulator loads the full UF2 and compares the program and bank with the build output.
The MT-32 mapping test covers channel reassignment, shared channels, rhythm, disabled parts, checksum rejection, pitch bend and GM reset.

The bus test checks captured writes, status lines, pitch, mode changes and DIAG. It reads I2S samples or PWM duty cycles.
The `flash` case verifies that a BIN update preserves the bank. The `flashBank` case checks a capacity error, a short transfer, a damaged page and a complete retry.
The emulator supplies the flash chip ID and the erase and program operations. It cannot measure physical flash timing.

The DOSBox test runs `SND2LPT.COM` in DOSBox-X on Windows with LPT1 connected to the emulated RP2040. It checks DIAG, all mode commands, `FLASH` with DOS 8.3 filenames and the seven resident drivers. The DOS client in `rp2040/mpu401.asm` checks timed notes, IRQ 9 and the return to UART.
The test compares the MIDI stream at the emulated pins. These tests do not measure electrical levels.

The bus test verifies the firmware and chip masks, including the inverted reply on ACK.
The GM.DLS and Roland tests also check the mode list when the bank is missing.

To test the compiled RISC-V firmware, build `ch32-psg`, `ch32-opl2` and `ch32-midi` in addition to the PY32 image.
Run `python3 tests/ch32_lpt.py`. It runs `SND2LPT.COM` with each CH32 image in Unicorn.
It checks every `LIST` entry and the ACK-only pin test.
For measured workloads, see [Performance](../README.md#performance) and [LPT load measurements](../docs/LPT_STRESS.md).

## Windows driver kit checks

Build the [Windows driver kit](../win/README.md#build-and-verify) with Open Watcom 2.0 first. Then run the binary header check and host unit tests with Python 3 and 32-bit MinGW GCC.

```powershell
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c common\mpu401.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c common\mpu401.c
build\test_win_core.exe
build\test_win_vxd.exe
```

`check_binaries.py` checks each file format.

- For `SND2LPT.VXD` and `SND2LPT.386`, it checks LE headers, object flags, DDB fields, exports and fixups.
- For `SND2LPT.DRV` and `SND2WIN.EXE`, it checks NE headers.
- For `SND2TRAY.EXE`, it checks the PE header and imports.

The C tests check PCVX commands, all seven multi-device synth modes, Windows 3.1/9x port traps and the automatic MIDI queue.
They also check Wave resampling, the IRQ8 fallback to DSS and the RP2040 port signals.
Firmware update tests check that the VxD reserves the port, blocks audio and pin probes, and releases the port after a timeout.
The Windows tests simulate all 66 pairs of crossed DB25 inputs, crossed return lines and a missing board.
They check that a corrupt reply blocks mode selection. They also test reconnection and a change of LPT address.
The VxD test simulates Windows services. It checks the MPU timer, virtual IRQ 9, polling and cleanup when a DOS session closes.
A test with a Windows installation must still check interrupt delivery.

For hardware checks, follow the [PCB instructions](../pcb/README.md). The [bench branch](https://github.com/xrip/SND2LPT/tree/bench) contains the separate PY32 diagnostic build. Disconnect the DB25 before you run a bench test.

## Roland MT-32 and CM-32L

Build the [Roland images](../rp2040/roland/README.md) first. Use the three ROM files in
`build/roland-roms`. For the independent reference, use the `instruments/PicoFaceCM/mt32emu`
directory and `tools/cm_extract/cm_make_tables.py` from
[PicoVintageSynthCollection at d38c8bf](https://github.com/Michi71/PicoVintageSynthCollection/tree/d38c8bf56908c7ce8ed26f06d7e5c6f6995d47a7).
The Python test needs host GCC and G++. Run it from the repository root.

```sh
python3 tests/roland/oracle.py /path/to/PicoVintageSynthCollection
python3 tests/roland/kernels.py 65536
node tests/roland/bench.mjs
node tests/roland/firmware.mjs b2.bin
node tests/roland/firmware.mjs b2.bin build/rp2040-pwm-roland/rp2040
node tests/roland/throughput.mjs b2.bin
node tests/rp2040/dosbox.mjs b2.bin dosbox-x.exe jemm build/rp2040-roland/rp2040
```

Run `kernels.py` on Linux or WSL with Unicorn 2.1.4 and Arm GCC. The Node tests use the same
rp2040js and boot ROM as the multi-device tests. The last command requires Windows and the DOSBox-X
setup described above. Use `build/rp2040-pwm-roland/rp2040` for the PWM DOSBox-X test.

- `oracle.py` checks the packed timbres, PCM and oscillators. It tests 128 programs and 85 rhythm keys per model.
  It also tests custom timbres, controllers, overlapping parts, note stealing and all 256 reverb settings.
  It saves reference samples of single notes in `build/la-dev`.
- `kernels.py` compares six Thumb routines with C code from Arm GCC.
  It checks registers, state and buffer limits. `bench.mjs` compares both versions in the simulator.
- `firmware.mjs` starts the UF2. It checks S2P writes and the I2S or PWM output.
  It sends a 16 KiB bank with 32 active partials at 350 ns per port access.
  It checks the retry after a page error and playback after the failed update.
  The simulator supplies the second core's boot handshake, SIO dividers and queues. Both cores run the linked code.
- `throughput.mjs` tests sustained DMA output and checks all 426 note attacks in Thumb code.
  It reports render time and output time separately.

### RP2040 timing model

Use the same boot ROM as for the bus tests. Build the two [Roland clock variants](../rp2040/roland/README.md#clock-selection) before the last two commands.

```sh
node tests/rp2040/bench.mjs b2.bin build/rp2040/rp2040
node tests/rp2040/bench.mjs b2.bin build/rp2040-pwm/rp2040
node tests/roland/throughput.mjs b2.bin build/rp2040-roland-250/rp2040
node tests/roland/throughput.mjs b2.bin build/rp2040-roland-400/rp2040
```

**Multi-device images.** `bench.mjs` loads the compiled image. Each test uses 32 ms of synthetic input.
The test sets the registers before it measures `vox_device_poll`.
Each call has space for a sample or a block. The count includes DC removal and writes to the audio ring.
It excludes idle calls, LPT interrupts and command processing.

The [performance table](../README.md#performance) uses the PWM results.
The 153.6 MHz column uses the clock and flash divider from the image.
The projections keep the same sample rates. They assume a flash divider of 4 at 250 MHz and 6 at 400 MHz.
Free time in percent equals `100 × (1 − cycles per frame × frames per second / clock in Hz)`.

**Roland images.** The time budget for a 32-frame block is 250,000 cycles at 250 MHz or 400,000 cycles at 400 MHz.
The test counts elapsed cycles across both cores, including waits for the other core.
It measures `la_render` separately from `audio_write_block`. The latter averaged 1,542 cycles for I2S.
PWM averaged 3,145 cycles at 250 MHz and 2,825 cycles at 400 MHz.

The factory sweep uses 32 blocks per program. Each program starts with 30 or 32 partials and room reverb.
A second test plays 32 different looping PCM waves at high pitch. It checks 256 blocks against the recorded checksums.
Use the slowest block to estimate the time available for extra work.

**Flash delays.** The emulator normally reads flash without delays.
[`flash.mjs`](rp2040/flash.mjs) models the [16 KiB XIP cache](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf#page=124) for sample reads.
It uses two ways, 8-byte lines, separate word fills and a least-recently-used replacement rule.
A cache miss costs 20 serial clock cycles plus 10 core cycles.
The two cores share the flash port with the 48 KiB PCM cache. The simulator accounts for background DMA transfers and gives XIP cache fills priority.
The model omits contention for SRAM and other bus traffic.

The estimates do not guarantee a deadline on hardware.
At 200 MHz the emulator estimated 752 µs for the slowest factory block.
The board took 773 µs. With 32 PCM loops, the emulator estimated 960 µs.
The longer GPIO test with bank uploads reached 982 µs.

### Physical RP2040 benchmark

Both tests use the 200 MHz build and two cores. A hardware timer measures each call to `la_render`.
Each block contains 32 stereo frames at 32 kHz. The deadline is one millisecond.

Neither test includes the LPT receiver, MIDI parsing or audio DMA. The two tests
use different sets of instruments. Their means do not isolate the cost of flash reads.

| Sample source | Workload with reverb | Blocks | Mean | Peak | Over 1 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| [SRAM](roland/rp2040-200mhz.csv) | Eight patches per model, 192 blocks each | 3,072 | 564.5 µs | 765 µs | 0 |
| [Quad SPI flash](roland/rp2040-xip-200mhz.csv) | All 128 programs per model, 32 blocks each | 8,192 | 510.9 µs | 773 µs | 0 |

Each case starts with 30 or 32 partials. The flash test also checks the first
256 frames without reverb for every program and each rhythm key from 24 to 108.
These 426 attacks are separate from the timing table. `oracle.py` reproduces
the recorded checksums with Munt.

Use a Pico SDK with TinyUSB. Model 0 is MT-32 and model 1 is CM-32L.

1. Build one of the tests below.
2. Copy its UF2 from `build/rp2040-roland/rp2040/` to the BOOTSEL drive.
3. After the measurement, open the new USB serial port at 115200 baud within 15 seconds.
4. Read the report through the `LAEND` line.

- `cmake --build --preset rp2040-roland --target roland_bench` builds
  `roland_bench.uf2`. It runs in SRAM, leaves flash untouched and restarts the
  installed application. Each `LA` line gives the model, program, partial count,
  total and maximum time in µs, blocks over 1 ms and checksum. Program 255
  selects a test patch with PCM wave 77.
- `cmake --build --preset rp2040-roland --target roland_xip_bench` builds
  `roland_xip_bench.uf2`. **This image replaces the application and sample bank.**
  Each `XIP` line starts with the model and the attack checksum. The next fields give the total and maximum time in µs.
  The final fields give the count of blocks over 1 ms and the polyphonic checksum.
  The board returns to BOOTSEL.
  Copy the required application UF2 back to the board.

### GPIO loopback

A separate test on a bare RP2040 used PIO to drive GP1–GP12 and sample the
audio pins. The receiver, both cores and the DMA channels ran at the same time.
The test used temporary wiring on GP18–GP20 for I2S and GP18–GP19 for PWM.
Current images use the PCB pins GP26–GP28.

The test applied DC removal and output conversion to the reference samples.
For each model, 2,170 I2S frames and 1,549 PWM periods matched after alignment.
The test covered an invalid DT1 checksum, two parts on channel 1, a disabled part, pitch bend, sustain and mode reset.

The DMA counter crossed zero during five uploads of 16 KiB each.
All 320 slots matched the expected first byte of the timbre name and the partial mask.

A heavier test played 32 different looping PCM waves and sent a 16 KiB bank
at each of nine pitch settings. Each run repeated the sweep 20 times. All
360 transfers completed. The 92,160 timed blocks met the deadline, the DMA
queues stayed ahead of playback and every sweep matched the Munt checksums.
Peak render times were 982 µs for CM-32L with I2S and 979 µs for MT-32 with PWM.

For the earlier application-only updater test, core 1 drove the LPT pins and core 0 received the VOXF
stream. It rejected a bad page and accepted all 338 pages of the GP18 I2S
application in a new transfer. USB readback matched all 43,204 application
bytes and all 1,151,948 bank bytes. These are digital tests on one module.
An external PC parallel port, PCB wiring and analog output still need a
separate check.
