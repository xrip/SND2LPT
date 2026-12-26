# SND2LPT checks

English · [Русский](README.ru.md)

Build the [firmware and DOS utility](../README.md#build-and-test) first. Run these commands from the repository root on Linux or WSL. The Python tests use Unicorn 2.1.4 and Arm GNU tools.

```sh
cc -O2 -std=c11 tests/ay_synth_test.c -o build/aytest
./build/aytest
cc -O2 -std=c11 -Ipy32 tests/midi_parser_test.c -o build/miditest
./build/miditest
python3 tests/arm_kernels.py
python3 tests/lpt_diag.py
python3 tests/lpt_flash.py
```

The C tests cover AY timers and envelopes, MIDI parsing and MT-32 program mapping. The Arm test compares one million frames per engine against C references for AY, CMS, MIDI and OPL2.

The DIAG test runs the DOS utility and the PY32 firmware with a simulated cable. It checks 66 input swaps, 24 fixed input levels, missing replies, status wiring and manual entry. It does not measure electrical levels or real port timing.

The FLASH test runs SND2LPT.COM against a simulated loader. It checks the four application images, a test image for RP2040, page checksums, image rejection and the final restart reply. It does not write to a physical device.

The RP2040 tests run the I2S (`rp2040`) firmware image in [rp2040js](https://github.com/wokwi/rp2040js) and need Node.js. The file headers list the other tools and downloads.

```sh
npm install --no-save rp2040js@1.4.4
node tests/rp2040/bus.mjs b2.bin
node tests/rp2040/dosbox.mjs b2.bin dosbox-x.exe jemm
```

The bus test replays the DOS driver port writes and checks the captured writes, status lines, audio pitch, DIAG echo and firmware update. The DOSBox test runs `SND2LPT.COM` in DOSBox-X on Windows with LPT1 connected to the emulated RP2040. It checks DIAG, all mode commands, `FLASH` and the six resident drivers. These tests do not measure electrical levels.

Build all CH32 presets separately. The Arm tests do not execute RISC-V instructions. For measured workloads, see [Performance](../README.md#performance) and [LPT load measurements](../docs/LPT_STRESS.md).

## Windows driver kit checks

Build the [Windows driver kit](../win/README.md#build-and-verify) with Open Watcom 2.0 first. Then run the binary header check and host unit tests with Python 3 and 32-bit MinGW GCC.

```powershell
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c
build\test_win_core.exe
build\test_win_vxd.exe
```

`check_binaries.py` validates the LE headers, object flags, DDB fields, exports, and fixups for `SND2LPT.VXD` and `SND2LPT.386`, the NE headers for `SND2LPT.DRV` and `SND2WIN.EXE`, and the PE header and imports for `SND2TRAY.EXE`. The C tests verify PCVX mode-switch encoding, all six synth dispatchers, Windows 3.1/9x port-trapping state transitions, auto-MIDI queueing, Wave resampling, IRQ8/DSS fallback, and RP2040 wire-protocol decoding.

For hardware checks, follow the [PCB instructions](../pcb/README.md). The [bench branch](https://github.com/xrip/SND2LPT/tree/bench) contains the separate PY32 diagnostic build. Disconnect the DB25 before you run a bench test.
