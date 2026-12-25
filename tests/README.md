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

The FLASH test runs SND2LPT.COM against a simulated loader. It checks the four application images, page checksums, image rejection and the final restart reply. It does not write to a physical device.

Build all CH32 presets separately. The Arm tests do not execute RISC-V instructions. For measured workloads, see [Performance](../README.md#performance) and [LPT load measurements](../docs/LPT_STRESS.md).

For hardware checks, follow the [PCB instructions](../pcb/README.md). The [bench branch](https://github.com/xrip/SND2LPT/tree/bench) contains the separate PY32 diagnostic build. Disconnect the DB25 before you run a bench test.
