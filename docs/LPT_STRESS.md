# LPT load test on PY32F003F18P6TU

## Result

The test device ran at approximately 48 MHz with the 128-frame audio buffer and the latest AY, MIDI, OPL2 and SID optimizations. All ten modes passed the no-input run with audio enabled. The first limit was usually the audio producer or command queue. The test counted every scheduled EXTI request, even during overload. An interrupt count alone cannot establish reliable playback.

Each sweep ran 187 cases, including 14 no-input baselines and 14 short bursts. The [recorded data](lpt-load.csv) contains the measured sweep. Rates below are input events per second over a 200 ms window. Each address and data pair costs two events. These results apply only to the tested patterns and build.

| Mode and workload | Highest passing rate tested | First failing rate tested | First failure |
| --- | ---: | ---: | --- |
| Covox | 100,000 bus changes | — | Direct 96 kHz sampling. No per-write capture guarantee |
| Stereo-On-1 | 100,000 | — | — |
| FTL | 100,000 | — | — |
| DSS | 7,000 | 10,000 | 585 writes while full |
| OPL2, nine FM channels, repeated pitch | 75,000 | 100,000 | 3,401 drops |
| OPL2, nine FM channels, alternating pitch | 30,000 | 40,000 | 1,325 drops |
| Tandy, four voices | 50,000 | — | All ACK completions counted |
| CMS, twelve voices | 20,000 | 30,000 | 871 underruns |
| MIDI, 24 panned voices, repeated note | 30,000 | 40,000 | 2,025 drops |
| MIDI, 24 panned voices, alternating notes | 20,000 | 30,000 | 41 drops |
| SID, three voices and filter | 40,000 | 50,000 | 582 underruns |
| AY, one expanded chip | 50,000 | 75,000 | 1,427 underruns |
| AY, two expanded chips | 30,000 | 40,000 | 446 underruns |
| AY, two compatibility chips | 40,000 | 50,000 | 659 underruns |

Every synth profile handled a separate 128-event burst without a command mismatch, FIFO drop or underrun. The burst rate was 100,000 events/s for all synths except Tandy, which used 50,000. DSS consumes 7,000 bytes/s. The generator deliberately ignored its full signal.

## OPL2, MIDI and SID

The test includes both repeated and changing values. For OPL2, profile 1 repeatedly writes 0xE8 to register 0xA8. Profile 2 alternates 0xA8 and 0xE8 at that register. For MIDI, profile 1 repeats note 28 and profile 2 alternates notes 28 and 92. Both use running status and velocity 92. These are synthetic workloads.

OPL2 refreshes only the pitch-dependent values that changed, and `.Lfm_nofb_loop` keeps both envelopes in registers with 2x unrolling. The nine-channel renderer now takes 843 cycles/frame. With the 128-frame audio buffer, repeated pitch writes pass up to 75,000 events/s. Alternating pitch writes pass at 30,000 events/s (`0` underruns at 40,000).

The Thumb-1 MIDI mixer advances phase and gain in registers. With all 24 slots occupied, one scan finds a matching key or the voice to replace. `midi_synth_render16()` zeroes only the active mono or stereo buffers, and pan lookup uses shifts only. At 24 voices, isolated synthesis fell to 779 cycles/frame centered and 978 cycles/frame panned. At 30,000 alternating events/s the input queue lost 41 of 6,000 commands (`0` underruns).

SID caches each voice's active ADSR rate and exponential prescaler periods, and inlines pure waveforms inside `sid_synth_sample()`. Isolated cost fell from 936 to 857 cycles/frame with the 2x SVF filter (`758` without filter), raising the passing LPT rate from 30,000 to 40,000 events/s.

## AY and CMS kernel comparison

The same chip and input patterns produced the following results before and after the assembly changes. TIM14 measured isolated synthesis costs. The load sweep ran separately with input handling and audio interrupts enabled.

| Workload | C cycles/frame | Thumb cycles/frame | Highest passing input rate, C → Thumb |
| --- | ---: | ---: | ---: |
| CMS, twelve voices | 620 | 507 | 10,000 → 20,000 |
| CMS, heavy envelope workload | 718 | 567 | — |
| AY, one expanded chip | 779 | 504 | 30,000 → 50,000 |
| AY, two compatibility chips | 994 | 653 | 10,000 → 40,000 |
| AY, two expanded chips | — | — | 3,125 → 30,000 |

AY caches each channel's waveform, short-period reciprocal and fixed stereo contribution on register writes. Folding compatibility and expanded noise into `ay_chip_step_m0` and placing `ay_synth_sample()` in `.ramfunc` cut dual compatibility synthesis from 849 to 653 cycles/frame. Dual expanded AY doubled from 15,000 to 30,000 passing events/s (`446` underruns at 40,000).

Run `python3 tests/arm_kernels.py` from the repository root on Linux or WSL with Arm GNU tools and Unicorn 2.1.4. This test compiles the C reference and Thumb functions into the same test image. It checks one million frames per engine. AY and CMS compare each frame. MIDI and OPL2 compare each 16-frame block. The OPL2 test also compares state after every register write. It does not access a serial port.

## How to repeat

Follow the [diagnostic build instructions](https://github.com/xrip/py32vox/tree/bench#uart-diagnostics) on the `bench` branch. Disconnect the LPT host and leave the UART adapter connected. The test drives pins. Do not connect a second output driver. Open the UART at 115200 8N1. Send H to check pins and interrupt rates, B for isolated workloads and L for the load sweep. Do not send other commands during the sweep. A terminal can see a break during OPL2 tests because PA2 doubles as D2. Wait for L complete.

TIM16 drives D6 on PA6. TIM14 alternates the address flag on PF0 where needed. TIM17 triggers DMA writes to EXTI SWIER while the CPU runs the IRQ handlers, command decoder, synthesizers and audio producer. Tandy uses TIM14 compare for ACK. Diagnostic counters add work. The input sequence repeats a two- or four-event pattern. Writes to different registers and different sound programs can have different costs.

For a synthesizer, check that scheduled requests, EXTI entries and decoded words agree. Check dropped, mismatch and underrun separately. An alternating-byte mismatch after a dropped word can persist because the comparison loses its phase. The counts are deltas within each test, including queue recovery for underruns. The H command also prints cumulative counters, which include time spent printing diagnostics over UART.

Covox reads the data bus directly. Stereo and FTL exercise the interrupt path without a synth FIFO. These tests do not compare every DAC output sample. The main sweep injects interrupts internally. A separate SRAM test generated real PB7 transitions using TIM17, with PF0 and PA6 supplied by TIM14 and TIM16. Neither setup checks the external LPT voltage levels, cable, DOS host timing, or analog output. Test those on the assembled board.

## Build and verification

- GCC 15.2.1, Cortex-M0+, Thumb, -O2. The release and instrumented bench builds differ. The benchmark UART shares pins with the data bus.
- The host AY regression test runs with `cc -O2 -std=c11 tests/ay_synth_test.c -o aytest && ./aytest`.
- The host MIDI parser and MT-32 test runs with `cc -O2 -std=c11 -Ipy32 tests/midi_parser_test.c -o midi_parser_test && ./midi_parser_test`.
- All four Thumb-1 kernels (`ay`, `cms`, `midi`, `opl2`) matched 1,000,000 frames and states against C references in `tests/arm_kernels.py` (Unicorn 2.1.4).
